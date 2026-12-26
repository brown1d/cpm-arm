/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "elf.h"

enum { TEXT = 1, RODATA, DATA, BSS, SECTIONS, MAX_SECTION = 128 * 1024,
       MAX_SYMBOLS = 512, MAX_RELOCS = 8192, MAX_LITERALS = 2048 };

struct symbol {
    char name[TK_NAME];
    uint32_t value, size, string;
    uint16_t section, index;
    uint8_t binding, type;
};
struct expression { unsigned symbol; int64_t addend; };
struct relocation { uint32_t offset; uint16_t section, symbol; uint8_t type; };
struct literal { struct expression value; uint32_t offset; unsigned section; bool placed; };
struct segment { uint32_t size, limit, alignment; char mapping; };

static const char *const section_names[] = {"", ".text", ".rodata", ".data", ".bss"};
static struct segment segments[SECTIONS];
static struct symbol symbols[MAX_SYMBOLS];
static struct relocation relocs[MAX_RELOCS];
static struct literal literals[MAX_LITERALS];
static unsigned symbol_count = SECTIONS, reloc_count, literal_count, literal_index;
static unsigned section, phase, line_number;
static const char *error;
static uint8_t source[MAX_SECTION], bytes[SECTIONS - 1][MAX_SECTION], object[860 * 1024];

static void fail(const char *message)
{
    if (!error) error = message;
}

static bool ident_char(char ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
           (ch >= '0' && ch <= '9') || ch == '_' || ch == '.';
}

static bool identifier(const char **text, char name[TK_NAME])
{
    const char *p = skip_spaces(*text);
    unsigned n = 0;
    if (*p >= '0' && *p <= '9') return false;
    while (ident_char(*p)) {
        if (n + 1 == TK_NAME) { fail("identifier too long"); return false; }
        name[n++] = *p++;
    }
    name[n] = 0;
    if (!n) return false;
    *text = skip_spaces(p);
    return true;
}

static unsigned find_symbol(const char *name)
{
    for (unsigned i = SECTIONS; i < symbol_count; ++i)
        if (same(name, symbols[i].name)) return i;
    if (phase == 2 || symbol_count == MAX_SYMBOLS) {
        fail(phase == 2 ? "unknown symbol" : "too many symbols");
        return 0;
    }
    unsigned i = symbol_count++;
    memcpy(symbols[i].name, name, slen(name) + 1);
    return i;
}

static bool expression(const char **p, struct expression *e)
{
    uint32_t n;
    char name[TK_NAME];
    *e = (struct expression){0};
    if (numeric(p, &n)) e->addend = n;
    else if (identifier(p, name)) {
        if (same(name, ".")) {
            e->symbol = section;
            e->addend = segments[section].size;
        } else e->symbol = find_symbol(name);
    } else return false;

    while (**p == '+' || **p == '-') {
        bool subtract = **p == '-';
        ++*p;
        if (numeric(p, &n)) e->addend += subtract ? -(int64_t)n : n;
        else if (subtract && e->symbol && identifier(p, name)) {
            unsigned other = same(name, ".") ? section : find_symbol(name);
            const struct symbol *left = &symbols[e->symbol], *right = &symbols[other];
            if (phase == 2 && (!left->section || left->section != right->section)) {
                fail("difference requires two symbols in the same section");
                return false;
            }
            e->addend += (int64_t)left->value - right->value;
            if (same(name, ".")) e->addend -= segments[section].size;
            e->symbol = 0;
        } else return false;
        if (e->addend < INT32_MIN || e->addend > UINT32_MAX) return false;
    }
    return !error;
}

static bool expr(const char **p, struct expression *e)
{
    *p = skip_spaces(*p);
    if (**p != '+' && **p != '-') return expression(p, e);
    bool negative = **p == '-';
    ++*p;
    if (!expression(p, e) || e->symbol) return false;
    if (negative) e->addend = -e->addend;
    return e->addend >= INT32_MIN && e->addend <= UINT32_MAX;
}

static bool constant(const char **p, int64_t *value)
{
    struct expression e;
    if (!expr(p, &e) || e.symbol) return false;
    *value = e.addend;
    return true;
}

static void emit(uint32_t value, unsigned width)
{
    struct segment *s = &segments[section];
    uint32_t limit = phase == 2 ? s->limit : section == BSS ? 0x01000000u : MAX_SECTION;
    if (!range(limit, s->size, width)) { fail("section size limit exceeded"); return; }
    if (phase == 2 && section != BSS)
        for (unsigned i = 0; i < width; ++i)
            bytes[section - 1][s->size + i] = (uint8_t)(value >> (i * 8));
    s->size += width;
}

static void space(uint32_t count)
{
    struct segment *s = &segments[section];
    uint32_t limit = phase == 2 ? s->limit : section == BSS ? 0x01000000u : MAX_SECTION;
    if (!range(limit, s->size, count)) fail("section size limit exceeded");
    else s->size += count;
}

static void mapping(char type)
{
    struct segment *s = &segments[section];
    if (section != TEXT || s->mapping == type) return;
    s->mapping = type;
    if (phase != 1) return;
    if (symbol_count == MAX_SYMBOLS) { fail("too many symbols"); return; }
    symbols[symbol_count++] = (struct symbol){.name = {'$', type, 0},
                                               .section = (uint16_t)section, .value = s->size};
}

static void alignment(uint32_t a)
{
    if (!power_of_two(a) || a > 4096) { fail("invalid section alignment"); return; }
    struct segment *s = &segments[section];
    if (s->alignment < a) s->alignment = a;
    uint32_t count = (-s->size) & (a - 1);
    if (section == TEXT && s->mapping == 'a' && !(count & 3))
        while (count && !error) { emit(0xe320f000, 4); count -= 4; }
    else space(count);
}

static void rel(unsigned symbol, unsigned type)
{
    if (phase == 1) return;
    if (reloc_count == MAX_RELOCS) { fail("too many relocations"); return; }
    relocs[reloc_count++] = (struct relocation){segments[section].size, section, symbol, type};
}

static void data_word(struct expression e, unsigned width)
{
    if (e.symbol) {
        if (width != 4) { fail("symbolic values require .word"); return; }
        rel(e.symbol, R_ABS32);
    }
    if ((width == 1 && (e.addend < -128 || e.addend > 255)) ||
        (width == 2 && (e.addend < -32768 || e.addend > 65535))) {
        fail("data value out of range");
        return;
    }
    emit((uint32_t)e.addend, width);
}

static void pool(void)
{
    bool aligned = false;
    unsigned count = phase == 1 ? literal_count : literal_index;
    for (unsigned i = 0; i < count && !error; ++i) {
        struct literal *l = &literals[i];
        if (l->section != section || l->placed) continue;
        if (!aligned) { alignment(4); mapping('d'); aligned = true; }
        if (phase == 1) l->offset = segments[section].size;
        else if (l->offset != segments[section].size) { fail("literal pool layout changed"); return; }
        data_word(l->value, 4);
        l->placed = true;
    }
}

static bool reg(const char **p, unsigned *r)
{
    char name[TK_NAME];
    const char *next = *p;
    if (!identifier(&next, name)) return false;
    if (same(name, "sp")) *r = 13;
    else if (same(name, "lr")) *r = 14;
    else if (same(name, "pc")) *r = 15;
    else if (same(name, "ip")) *r = 12;
    else {
        const char *number = name + 1;
        uint32_t n;
        if (name[0] != 'r' || !numeric(&number, &n) || *number || n > 15) return false;
        *r = n;
    }
    *p = next;
    return true;
}

static bool immediate(uint32_t value, uint32_t *result)
{
    for (unsigned rot = 0; rot < 16; ++rot) {
        if (value <= 255) { *result = value | rot << 8; return true; }
        value = (value << 2) | (value >> 30);
    }
    return false;
}

static bool operand2(const char **p, uint32_t *value)
{
    if (take(p, '#')) {
        int64_t n;
        if (!constant(p, &n) || !immediate((uint32_t)n, value)) return false;
        *value |= 1u << 25;
        return true;
    }
    unsigned rm;
    if (!reg(p, &rm)) return false;
    *value = rm;
    if (!take(p, ',')) return true;
    char shift[TK_NAME];
    const char *const names[] = {"lsl", "lsr", "asr", "ror"};
    if (!identifier(p, shift) || !take(p, '#')) return false;
    for (unsigned i = 0; i < 4; ++i) {
        if (!same(shift, names[i])) continue;
        int64_t n;
        if (!constant(p, &n) || n < 0 || n > (i == 1 || i == 2 ? 32 : 31) ||
            (!n && i != 0)) return false;
        *value |= ((uint32_t)n & 31) << 7 | i << 5;
        return true;
    }
    return false;
}

enum opcode_kind { ALU, MOVE, COMPARE, BRANCH, BX, STACK, MEMORY, ADR, SIMPLE };
struct opcode { const char *name; unsigned kind; uint32_t code; };
static const struct opcode opcodes[] = {
    {"and",ALU,0}, {"eor",ALU,1}, {"sub",ALU,2}, {"rsb",ALU,3}, {"add",ALU,4},
    {"adc",ALU,5}, {"sbc",ALU,6}, {"tst",COMPARE,8}, {"teq",COMPARE,9},
    {"cmp",COMPARE,10}, {"cmn",COMPARE,11}, {"orr",ALU,12}, {"mov",MOVE,13},
    {"bic",ALU,14}, {"mvn",MOVE,15}, {"b",BRANCH,0}, {"bl",BRANCH,1},
    {"bx",BX,0x012fff10}, {"blx",BX,0x012fff30}, {"push",STACK,0x092d0000},
    {"pop",STACK,0x08bd0000}, {"ldr",MEMORY,0x04100000}, {"ldrb",MEMORY,0x04500000},
    {"str",MEMORY,0x04000000}, {"strb",MEMORY,0x04400000}, {"adr",ADR,0},
    {"nop",SIMPLE,0x0320f000}, {"udf",SIMPLE,0x07f000f0}
};

static int condition(const char *s)
{
    const char *const names[] = {"eq","ne","cs","cc","mi","pl","vs","vc","hi","ls","ge","lt","gt","le","al"};
    if (!*s) return 14;
    if (same(s, "hs")) return 2;
    if (same(s, "lo")) return 3;
    for (int i = 0; i < 15; ++i) if (same(s, names[i])) return i;
    return -1;
}

static const struct opcode *decode(const char *text, uint32_t *cond, bool *flags)
{
    for (unsigned i = 0; i < sizeof opcodes / sizeof *opcodes; ++i) {
        const struct opcode *op = &opcodes[i];
        if (!starts(text, op->name)) continue;
        const char *suffix = text + slen(op->name);
        *flags = (op->kind == ALU || op->kind == MOVE) && *suffix == 's';
        int cc = condition(suffix + (*flags ? 1 : 0));
        if (cc >= 0) { *cond = (uint32_t)cc << 28; return op; }
    }
    return NULL;
}

static bool register_list(const char **p, uint32_t *mask)
{
    if (!take(p, '{')) return false;
    *mask = 0;
    do {
        unsigned first, last;
        if (!reg(p, &first)) return false;
        last = first;
        if (take(p, '-') && (!reg(p, &last) || last < first)) return false;
        for (; first <= last; ++first) *mask |= 1u << first;
    } while (take(p, ','));
    return take(p, '}');
}

static bool literal(const char **p, unsigned rd, uint32_t *code)
{
    struct expression e;
    if (!expr(p, &e)) return false;
    if (phase == 1) {
        if (literal_count == MAX_LITERALS) { fail("too many literals"); return false; }
        literals[literal_count++] = (struct literal){.value = e, .section = section};
    } else {
        if (literal_index >= literal_count) return false;
        struct literal *l = &literals[literal_index++];
        l->value = e;
        int32_t delta = (int32_t)l->offset - (int32_t)segments[section].size - 8;
        if (delta < -4095 || delta > 4095) { fail("literal out of range; insert .ltorg"); return false; }
        *code = 0x051f0000 | rd << 12 |
                (delta < 0 ? (uint32_t)-delta : 0x00800000 | (uint32_t)delta);
    }
    return true;
}

static bool memory(const char **p, uint32_t *code)
{
    unsigned rd, rn;
    if (!reg(p, &rd) || !take(p, ',')) return false;
    if (*code == 0x04100000 && take(p, '=')) return literal(p, rd, code);
    if (!take(p, '[') || !reg(p, &rn)) return false;
    int64_t offset = 0;
    if (take(p, ',') && (!take(p, '#') || !constant(p, &offset))) return false;
    if (!take(p, ']')) return false;
    bool writeback = take(p, '!');
    bool post = take(p, ',');
    if (post && (writeback || offset || !take(p, '#') || !constant(p, &offset))) return false;
    if (offset < -4095 || offset > 4095) return false;
    *code |= rn << 16 | rd << 12 | (!post ? 1u << 24 : 0) |
             (writeback ? 1u << 21 : 0) |
             (offset < 0 ? (uint32_t)-offset : (1u << 23) | (uint32_t)offset);
    return true;
}

static bool instruction(const char *name, const char *p)
{
    uint32_t cond, code, op2;
    bool flags;
    const struct opcode *op = decode(name, &cond, &flags);
    if (!op) { fail("unsupported A32 instruction"); return false; }
    if (section != TEXT || segments[section].size % 4) {
        fail("instruction requires word-aligned .text"); return false;
    }
    if (segments[TEXT].alignment < 4) segments[TEXT].alignment = 4;
    mapping('a');
    unsigned rd = 0, rn = 0;
    struct expression target;
    code = op->code;
    switch (op->kind) {
    case ALU: case MOVE: case COMPARE:
        if (op->kind != COMPARE && (!reg(&p, &rd) || !take(&p, ','))) return false;
        if (op->kind != MOVE && (!reg(&p, &rn) || !take(&p, ','))) return false;
        if (!operand2(&p, &op2)) return false;
        code = op->code << 21 | ((flags || op->kind == COMPARE) ? 1u << 20 : 0) |
               rn << 16 | rd << 12 | op2;
        break;
    case BRANCH: {
        if (!expr(&p, &target) || !target.symbol) return false;
        int64_t delta = target.addend - 8;
        const struct symbol *s = &symbols[target.symbol];
        if (phase == 2) {
            if (s->section == TEXT && s->binding == B_LOCAL)
                delta += (int64_t)s->value - segments[section].size;
            else rel(target.symbol, op->code && cond == 0xe0000000 ? R_CALL : R_JUMP24);
            if (delta % 4 || delta < -0x02000000 || delta > 0x01fffffc) {
                fail("branch displacement out of range or misaligned"); return false;
            }
        }
        code = 0x0a000000 | op->code << 24 | ((uint32_t)(delta / 4) & 0xffffff);
        break;
    }
    case BX:
        if (!reg(&p, &rn)) return false;
        code |= rn;
        break;
    case STACK:
        if (!register_list(&p, &op2)) return false;
        code |= op2;
        break;
    case MEMORY:
        if (!memory(&p, &code)) return false;
        break;
    case ADR:
        if (!reg(&p, &rd) || !take(&p, ',') || !expr(&p, &target) || !target.symbol) return false;
        if (phase == 2) {
            if (symbols[target.symbol].section != TEXT) { fail("ADR requires a .text label"); return false; }
            int64_t delta = target.addend + symbols[target.symbol].value - segments[section].size - 8;
            if (!immediate((uint32_t)(delta < 0 ? -delta : delta), &op2)) return false;
            code = (delta < 0 ? 0x024f0000 : 0x028f0000) | rd << 12 | op2;
        }
        break;
    case SIMPLE:
        if (op->code == 0x07f000f0) {
            int64_t n;
            take(&p, '#');
            if (!constant(&p, &n) || n < 0 || n > 65535) return false;
            code |= ((uint32_t)n & 0xfff0) << 4 | ((uint32_t)n & 15);
        }
        break;
    }
    if (*p) return false;
    emit(cond | code, 4);
    return !error;
}

static bool strings(const char *p, bool terminate)
{
    do {
        if (*p++ != '"') return false;
        while (*p && *p != '"') {
            uint8_t c = (uint8_t)*p++;
            if (c == '\\') {
                c = (uint8_t)*p++;
                switch (c) {
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case '0': c = 0; break;
                case '"': case '\\': break;
                default: return false;
                }
            }
            emit(c, 1);
        }
        if (*p++ != '"') return false;
        if (terminate) emit(0, 1);
    } while (take(&p, ','));
    return !*skip_spaces(p);
}

static bool directive(const char *name, const char *p)
{
    char token[TK_NAME];
    if (same(name, ".section")) {
        if (!identifier(&p, token) || *p) return false;
        name = token;
    }
    for (unsigned i = TEXT; i <= BSS; ++i)
        if (same(name, section_names[i])) {
            section = i;
            return !*p;
        }

    if (same(name, ".global") || same(name, ".globl") || same(name, ".extern") || same(name, ".weak")) {
        do {
            if (!identifier(&p, token)) return false;
            unsigned i = find_symbol(token);
            if (phase == 1 && i) symbols[i].binding = same(name, ".weak") ? B_WEAK : B_GLOBAL;
        } while (take(&p, ','));
        return !*p;
    }
    if (same(name, ".type") || same(name, ".size")) {
        if (!identifier(&p, token)) return false;
        unsigned i = find_symbol(token);
        if (!i || !take(&p, ',')) return false;
        if (same(name, ".size")) {
            int64_t n;
            if (!constant(&p, &n)) return false;
            if (phase == 2 && n >= 0) symbols[i].size = (uint32_t)n;
            return !*p && (phase == 1 || n >= 0);
        }
        if (!take(&p, '%') && !take(&p, '@')) return false;
        if (same(p, "function")) symbols[i].type = T_FUNC;
        else if (same(p, "object")) symbols[i].type = T_OBJECT;
        else return false;
        return true;
    }
    if (same(name, ".arm")) return !*p;
    if (same(name, ".syntax")) return same(p, "unified");
    if (same(name, ".ltorg") || same(name, ".pool")) { pool(); return !*p; }
    if (same(name, ".space") || same(name, ".skip") || same(name, ".zero") ||
        same(name, ".align") || same(name, ".balign") || same(name, ".p2align")) {
        int64_t n;
        if (!constant(&p, &n) || *p || n < 0) return false;
        if (same(name, ".align") || same(name, ".p2align")) {
            if (n > 12) return false;
            alignment(1u << n);
        } else if (same(name, ".balign")) alignment((uint32_t)n);
        else { mapping('d'); space((uint32_t)n); }
        return !error;
    }

    if (section == BSS) { fail("initialized data in .bss"); return false; }
    mapping('d');
    if (same(name, ".ascii") || same(name, ".asciz")) return strings(p, same(name, ".asciz"));
    unsigned width = same(name, ".byte") ? 1 : same(name, ".hword") ? 2 : same(name, ".word") ? 4 : 0;
    if (!width) { fail("unsupported directive"); return false; }
    do {
        struct expression e;
        if (!expr(&p, &e)) return false;
        data_word(e, width);
    } while (take(&p, ','));
    return !*p && !error;
}

static void parse_line(char *line)
{
    bool quoted = false;
    for (char *p = line; *p; ++p) {
        if (quoted && *p == '\\' && p[1]) { ++p; continue; }
        if (*p == '"') quoted = !quoted;
        if (!quoted && (*p == '@' || *p == ';' || (*p == '/' && p[1] == '/'))) {
            /* @function and @object are accepted as .type operands. */
            if (*p == '@' && (starts(p, "@function") || starts(p, "@object"))) continue;
            *p = 0;
            break;
        }
    }
    const char *at = skip_spaces(line);
    while (*at && !error) {
        char token[TK_NAME];
        if (!identifier(&at, token)) { fail("expected a label, directive or instruction"); return; }
        if (take(&at, ':')) {
            if (phase == 1) {
                unsigned i = find_symbol(token);
                if (symbols[i].section) fail("duplicate label");
                else if (i) {
                    symbols[i].section = section;
                    symbols[i].value = segments[section].size;
                }
            }
            continue;
        }
        char *end = line + slen(line);
        while (end > at && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
        if (!(token[0] == '.' ? directive(token, at) : instruction(token, at)))
            fail("invalid operands or expression");
        return;
    }
}

static void assemble_pass(struct bytes input)
{
    section = TEXT;
    line_number = 1;
    for (unsigned i = TEXT; i <= BSS; ++i) {
        segments[i].size = 0;
        segments[i].mapping = 0;
    }
    for (uint32_t at = 0; at < input.size && !error;) {
        char line[512];
        unsigned used = 0;
        while (at < input.size && input.data[at] != TEXT_EOF && input.data[at] != '\r' && input.data[at] != '\n') {
            if (!input.data[at]) { fail("NUL in source line"); break; }
            if (used + 1 == sizeof line) { fail("source line too long"); break; }
            line[used++] = (char)input.data[at++];
        }
        if (error) break;
        line[used] = 0;
        parse_line(line);
        if (error) break;
        if (at == input.size || input.data[at] == TEXT_EOF) break;
        if (input.data[at++] == '\r' && at < input.size && input.data[at] == '\n') ++at;
        ++line_number;
    }
    for (section = TEXT; section <= BSS && !error; ++section) pool();
}

static struct bytes output_object(void)
{
    enum { ATTR = SECTIONS, RELTEXT, RELRO, RELDATA, SYMBOLS, STRINGS, NAMES, COUNT };
    static const uint8_t attributes[] = {
        'A',28,0,0,0,'a','e','a','b','i',0,1,18,0,0,0,
        5,'7','-','A',0,6,10,7,'A',8,1,28,0
    };
    const char *names[] = {"", ".text", ".rodata", ".data", ".bss", ".ARM.attributes",
                          ".rel.text", ".rel.rodata", ".rel.data", ".symtab", ".strtab", ".shstrtab"};
    struct elf_section headers[COUNT] = {0};
    struct writer w = {object, 0, sizeof object, false};
    uint8_t *h = reserve(&w, ELF_HEADER);
    for (unsigned i = TEXT; i <= BSS; ++i) {
        struct segment *s = &segments[i];
        align_writer(&w, s->alignment);
        unsigned flags = F_ALLOC | (i == TEXT ? F_EXEC : i >= DATA ? F_WRITE : 0);
        headers[i] = (struct elf_section){.type = i == BSS ? S_NOBITS : S_PROGBITS, .flags = flags,
                                         .offset = w.size, .size = s->size, .align = s->alignment};
        if (i != BSS) append(&w, bytes[i - 1], s->size);
    }
    headers[ATTR] = (struct elf_section){.type = S_ATTRIBUTES, .offset = w.size,
                                         .size = sizeof attributes, .align = 1};
    append(&w, attributes, sizeof attributes);

    uint32_t start = w.size;
    w8(&w, 0);
    for (unsigned i = SECTIONS; i < symbol_count; ++i) {
        symbols[i].string = w.size - start;
        append(&w, symbols[i].name, slen(symbols[i].name) + 1);
    }
    headers[STRINGS] = (struct elf_section){.type = S_STRTAB, .offset = start, .size = w.size - start, .align = 1};
    align_writer(&w, 4);
    start = w.size;
    unsigned index = 0, first_global = 0;
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < symbol_count; ++i) {
            struct symbol *s = &symbols[i];
            if ((s->binding != B_LOCAL) != (pass != 0)) continue;
            s->index = index++;
            elf_put_symbol(&w, (struct elf_symbol){s->string, s->value, s->size,
                                                   (s->binding << 4) | s->type, 0, s->section});
        }
        if (!pass) first_global = index;
    }
    headers[SYMBOLS] = (struct elf_section){.type = S_SYMTAB, .offset = start, .size = w.size - start,
                                           .link = STRINGS, .info = first_global, .align = 4, .entry = ELF_SYMBOL};
    for (unsigned i = TEXT; i <= DATA; ++i) {
        start = w.size;
        for (unsigned j = 0; j < reloc_count; ++j) {
            struct relocation r = relocs[j];
            if (r.section != i) continue;
            w32(&w, r.offset);
            w32(&w, (uint32_t)symbols[r.symbol].index << 8 | r.type);
        }
        headers[RELTEXT + i - TEXT] = (struct elf_section){.type = S_REL, .offset = start,
             .size = w.size - start, .link = SYMBOLS, .info = i, .align = 4, .entry = ELF_REL};
    }
    start = w.size;
    for (unsigned i = 0; i < COUNT; ++i) {
        headers[i].name = w.size - start;
        append(&w, names[i], slen(names[i]) + 1);
    }
    headers[NAMES].type = S_STRTAB;
    headers[NAMES].offset = start;
    headers[NAMES].size = w.size - start;
    headers[NAMES].align = 1;
    align_writer(&w, 4);

    memcpy(h, "\177ELF\1\1\1", 7);
    put16(h + 16, 1); put16(h + 18, ELF_ARM); put32(h + 20, 1);
    put32(h + 32, w.size); put32(h + 36, 0x05000000);
    put16(h + 40, ELF_HEADER); put16(h + 46, ELF_SECTION);
    put16(h + 48, COUNT); put16(h + 50, NAMES);
    for (unsigned i = 0; i < COUNT; ++i) elf_put_section(&w, headers[i]);
    if (w.failed) fail("ELF output exceeds working memory");
    return (struct bytes){object, w.size};
}

void app_main(void *basepage)
{
    const char *args = utility_start(basepage);
    struct file_name name, out;
    if (!parse_name(&args, &name) || !extension(&name, "S")) {
        report("ASARM", "use ASARM SOURCE.S [OUTPUT.O]"); return;
    }
    out = name;
    set_extension(&out, "O");
    if ((*args && !parse_name(&args, &out)) || *args || !extension(&out, "O")) {
        report("ASARM", "use ASARM SOURCE.S [OUTPUT.O]"); return;
    }
    struct bytes input;
    const char *result = read_file(&name, source, sizeof source, &input);
    if (result) { report("ASARM", result); return; }
    for (unsigned i = TEXT; i <= BSS; ++i) {
        symbols[i] = (struct symbol){.section = i, .type = T_SECTION};
        segments[i].alignment = 1;
    }
    phase = 1;
    assemble_pass(input);
    if (!error) {
        for (unsigned i = SECTIONS; i < symbol_count; ++i)
            if (!symbols[i].section && !symbols[i].binding) {
                say(symbols[i].name);
                say(": ");
                fail("undefined symbol (declare an external with .global or .extern)");
                break;
            }
    }
    if (!error) {
        for (unsigned i = TEXT; i <= BSS; ++i) segments[i].limit = segments[i].size;
        for (unsigned i = 0; i < literal_count; ++i) literals[i].placed = false;
        phase = 2;
        assemble_pass(input);
    }
    if (error) {
        char text[13]; file_text(&name, text);
        say(text); say(":"); decimal(line_number); say(": "); report("ASARM", error);
        return;
    }
    struct bytes output = output_object();
    result = error ? error : write_file(&out, output, true);
    report("ASARM", result ? result : "object saved and synced");
}
