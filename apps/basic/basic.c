/* SPDX-License-Identifier: GPL-3.0-or-later */
/* CP/M-ARM BASIC. Line lookup, statement stepping, the operator stack
   and FOR/GOSUB frames follow FNDLIN, NEWSTT, FRMEVL and FOR/GOSUB in
   Microsoft's 1983 GW-BASIC (GWMAIN.ASM, GWEVAL.ASM), copyright Microsoft.
   See BASIC.LIC for the original source license. */
#include <cpm.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../cpm/terminal_abi.h"

enum { LINE_MAX = 255, TEXT_MAX = 127, PROGRAM_MAX = 4096, VAR_MAX = 128,
       STACK_MAX = 32, STREAM_MAX = 8, EXPR_MAX = 10, LINE_NUMBER_MAX = 65529 };
enum { NAME = 256, NUMBER, STRING, LE, GE, NE, BAD };
enum { END = -1, DIRECT = -2 };
typedef struct { unsigned number; char *text; } Line;
typedef struct { unsigned count; Line line[PROGRAM_MAX]; } Program;
typedef struct { int line; unsigned offset; } Position;
typedef struct { float number; char text[TEXT_MAX + 1]; int string; } Value;
typedef struct { char name[LINE_MAX + 1]; Value scalar, *array; unsigned length; } Variable;
typedef struct {
    const char *cursor, *start;
    int token, depth;
    Value value;
    char name[LINE_MAX + 1];
} Parser;
typedef struct {
    int subroutine;
    Position resume;
    Variable *variable;
    float limit, step;
} Frame;

static Program program, staged;
static Variable variables[VAR_MAX];
static unsigned variable_count, frame_count;
static Frame frames[STACK_MAX];
static FILE *streams[STREAM_MAX];
static unsigned stream_writes;
static const char *error;
static Position data_position;
static Parser data_parser;
static int data_active, stopped, exiting, after_cr, pending = -1;

static void fail(const char *message) { if (!error) error = message; }
static void file_failure(void)
{
    switch (errno) {
    case ENOENT: fail("File not found"); break;
    case EACCES:
    case EROFS: fail("Disk or file is read-only"); break;
    case EEXIST: fail("Backup already exists"); break;
    case ENOSPC: fail("Disk or directory is full"); break;
    default: fail(strerror(errno)); break;
    }
}
static int digit(int c) { return c >= '0' && c <= '9'; }
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; }
static int letter(int c) { return upper(c) >= 'A' && upper(c) <= 'Z'; }
static int space(int c) { return c == ' ' || c == '\t'; }
static int finished(const Parser *p) { return !p->token || p->token == ':' || p->token == '\''; }
static int named(const Parser *p, const char *s) { return p->token == NAME && !strcmp(p->name, s); }

static void next(Parser *p)
{
    const char *s = p->cursor;
    while (space(*s)) ++s;
    p->start = s;
    int c = (unsigned char)*s;
    if (!c) { p->token = 0; p->cursor = s; return; }
    ++s;
    p->token = c;
    if (letter(c)) {
        unsigned used = 0;
        p->name[used++] = upper(c);
        while (letter(*s) || digit(*s)) p->name[used++] = upper(*s++);
        if (*s == '$' || *s == '%' || *s == '!') p->name[used++] = *s++;
        p->name[used] = 0;
        p->token = NAME;
    } else if (digit(c) || (c == '.' && digit(*s))) {
        double n = 0, scale = 1;
        --s;
        while (digit(*s)) n = 10 * n + (*s++ - '0');
        if (*s == '.') {
            ++s;
            while (digit(*s)) { scale *= .1; n += (*s++ - '0') * scale; }
        }
        if (upper(*s) == 'E') {
            ++s;
            int negative = *s == '-';
            if (*s == '+' || *s == '-') ++s;
            unsigned exponent = 0;
            if (!digit(*s)) p->token = BAD;
            while (digit(*s)) {
                if (exponent < 100) exponent = exponent * 10 + (*s - '0');
                ++s;
            }
            if (exponent > 90) p->token = BAD;
            while (exponent && exponent <= 90) { n *= negative ? .1 : 10; --exponent; }
        }
        if (*s == '!' || *s == '%') ++s;
        if (p->token == BAD || n > 3.402823466e38) p->token = BAD;
        else { p->token = NUMBER; p->value = (Value){.number = (float)n}; }
    } else if (c == '"') {
        unsigned used = 0;
        p->value = (Value){.string = 1};
        while (*s && *s != '"') {
            if (used < TEXT_MAX) p->value.text[used] = *s;
            ++used;
            ++s;
        }
        if (*s != '"' || used > TEXT_MAX) p->token = BAD;
        else { ++s; p->token = STRING; }
    } else if (c == '<' && (*s == '=' || *s == '>')) {
        p->token = *s++ == '=' ? LE : NE;
    } else if (c == '>' && *s == '=') {
        ++s;
        p->token = GE;
    }
    p->cursor = s;
}

static Parser parse(const char *s)
{
    Parser p = {.cursor = s};
    next(&p);
    return p;
}

static int take(Parser *p, int token)
{
    if (p->token != token) return 0;
    next(p);
    return 1;
}

static int word(Parser *p, const char *name)
{
    if (!named(p, name)) return 0;
    next(p);
    return 1;
}

static void require(Parser *p, int token)
{
    if (!take(p, token)) fail("Syntax error");
}

static void end_statement(const Parser *p)
{
    if (!finished(p)) fail("Syntax error");
}

static int integer(float n, int minimum, int maximum)
{
    if (!(n >= minimum && n <= maximum)) { fail("Overflow or illegal quantity"); return 0; }
    return (int)n;
}

static float numeric(Value value)
{
    if (value.string) fail("Type mismatch");
    return value.number;
}

static float checked(double n)
{
    if (!(n >= -3.402823466e38 && n <= 3.402823466e38)) { fail("Overflow"); return 0; }
    return (float)n;
}

static float converted(const Variable *v, float n)
{
    if (!strchr(v->name, '%')) return n;
    double rounded = n < 0 ? n - .5 : n + .5;
    if (!(rounded > -32769 && rounded < 32768)) { fail("Integer overflow"); return 0; }
    return (int)rounded;
}

static Value expression(Parser *, unsigned);

static Variable *variable(Parser *p)
{
    if (p->token != NAME) { fail("Expected variable"); return NULL; }
    Variable *v = NULL;
    for (unsigned i = 0; i < variable_count; ++i)
        if (!strcmp(p->name, variables[i].name)) { v = &variables[i]; break; }
    if (!v) {
        if (variable_count == VAR_MAX) { fail("Too many variables"); return NULL; }
        v = &variables[variable_count++];
        strcpy(v->name, p->name);
        v->scalar.string = strchr(v->name, '$') != NULL;
    }
    next(p);
    return v;
}

static void allocate(Variable *v, unsigned last)
{
    v->array = calloc(last + 1, sizeof(Value));
    if (!v->array) { fail("Out of memory"); return; }
    v->length = last + 1;
    for (unsigned i = 0; i < v->length; ++i) v->array[i].string = v->scalar.string;
}

static Value *subscript(Parser *p, Variable *v)
{
    if (!v) return NULL;
    if (!take(p, '(')) return &v->scalar;
    int index = integer(numeric(expression(p, 1)), 0, 4095);
    require(p, ')');
    if (error) return NULL;
    if (!v->array) allocate(v, 10);
    if ((unsigned)index >= v->length) { fail("Subscript out of range"); return NULL; }
    return &v->array[index];
}

static int stream_number(Parser *p)
{
    take(p, '#');
    return integer(numeric(expression(p, 1)), 1, STREAM_MAX - 1);
}

static FILE *stream(int slot, int writing)
{
    if (slot <= 0 || !streams[slot] || (!!(stream_writes & (1u << slot)) != writing)) {
        fail("Bad file number or mode");
        return NULL;
    }
    return streams[slot];
}

static Value atom(Parser *p)
{
    Value value = {0};
    if (p->token == NUMBER || p->token == STRING) { value = p->value; next(p); }
    else if (take(p, '(')) { value = expression(p, 1); require(p, ')'); }
    else if (take(p, '-')) value.number = -numeric(expression(p, 8));
    else if (take(p, '+')) value.number = numeric(expression(p, 8));
    else if (word(p, "NOT")) value.number = ~integer(numeric(expression(p, 3)), -32768, 32767);
    else if (word(p, "EOF")) {
        require(p, '(');
        int slot = stream_number(p);
        require(p, ')');
        FILE *file = stream(slot, 0);
        if (file) {
            int c = fgetc(file);
            if (ferror(file)) fail("Read error");
            else if (c == EOF) value.number = -1;
            else if (ungetc(c, file) == EOF) fail("Read error");
        }
    } else {
        Variable *v = variable(p);
        Value *item = subscript(p, v);
        if (item) value = *item;
    }
    return value;
}

static unsigned precedence(const Parser *p)
{
    if (named(p, "OR")) return 1;
    if (named(p, "AND")) return 2;
    if (p->token == '<' || p->token == '>' || p->token == '=' ||
        p->token == LE || p->token == GE || p->token == NE) return 4;
    if (p->token == '+' || p->token == '-') return 5;
    if (p->token == '*' || p->token == '/') return 6;
    if (p->token == '^') return 9;
    return 0;
}

static Value apply(Value a, Value b, int op, unsigned priority)
{
    if (a.string != b.string) { fail("Type mismatch"); return (Value){0}; }
    if (priority == 4) {
        int order = a.string ? strcmp(a.text, b.text) : (a.number > b.number) - (a.number < b.number);
        int test = op == '=' ? !order : op == NE ? order != 0 :
                   op == '<' ? order < 0 : op == LE ? order <= 0 :
                   op == '>' ? order > 0 : order >= 0;
        return (Value){.number = test ? -1 : 0};
    }
    if (a.string) {
        if (op != '+' || strlen(a.text) + strlen(b.text) > TEXT_MAX)
            fail("Type mismatch or string too long");
        else strcat(a.text, b.text);
        return a;
    }
    double x = a.number, y = b.number, result = 0;
    if (op == '+') result = x + y;
    else if (op == '-') result = x - y;
    else if (op == '*') result = x * y;
    else if (op == '/') { if (y == 0) fail("Division by zero"); else result = x / y; }
    else if (op == '^') {
        int exponent = integer(b.number, -127, 127);
        if (exponent != y) fail("Exponent must be an integer");
        if (exponent < 0) { if (!x) fail("Division by zero"); else x = 1 / x; exponent = -exponent; }
        result = 1;
        while (exponent-- && !error) result = checked(result * x);
    } else {
        int left = integer(a.number, -32768, 32767), right = integer(b.number, -32768, 32767);
        result = priority == 2 ? left & right : left | right;
    }
    return (Value){.number = checked(result)};
}

/* FRMEVL reduces operators as soon as a new operator of lower priority
   arrives. Bounded precedence descent represents that pending stack here. */
static Value expression(Parser *p, unsigned minimum)
{
    if (++p->depth > EXPR_MAX) { --p->depth; fail("Expression too complex"); return (Value){0}; }
    Value left = atom(p);
    unsigned priority;
    while (!error && (priority = precedence(p)) >= minimum) {
        int op = p->token;
        next(p);
        Value right = expression(p, priority + (op != '^'));
        if (!error) left = apply(left, right, op, priority);
    }
    --p->depth;
    return left;
}

static void assign(Variable *v, Value *target, Value source)
{
    if (!target || error) return;
    if (source.string != target->string) { fail("Type mismatch"); return; }
    if (!source.string) source.number = converted(v, source.number);
    if (!error) *target = source;
}

/* FNDLIN returns the exact match or the first higher line. */
static unsigned find(const Program *source, unsigned number)
{
    unsigned low = 0, high = source->count;
    while (low < high) {
        unsigned mid = low + (high - low) / 2;
        if (source->line[mid].number < number) low = mid + 1;
        else high = mid;
    }
    return low;
}

static void clear_program(Program *source)
{
    for (unsigned i = 0; i < source->count; ++i) free(source->line[i].text);
    source->count = 0;
}

static unsigned line_number(const char **input)
{
    unsigned number = 0;
    while (space(**input)) ++*input;
    if (!digit(**input)) return 0;
    while (digit(**input)) {
        if (number <= LINE_NUMBER_MAX) number = number * 10 + (**input - '0');
        ++*input;
    }
    while (space(**input)) ++*input;
    if (!number || number > LINE_NUMBER_MAX) fail("Invalid line number");
    return number;
}

static void store_line(Program *source, unsigned number, const char *text)
{
    if (error) return;
    unsigned index = find(source, number);
    int match = index < source->count && source->line[index].number == number;
    if (!*text) {
        if (match) {
            free(source->line[index].text);
            --source->count;
            memmove(source->line + index, source->line + index + 1, (source->count - index) * sizeof(Line));
        }
        return;
    }
    if (!match && source->count == PROGRAM_MAX) { fail("Program too large"); return; }
    char *copy = malloc(strlen(text) + 1);
    if (!copy) { fail("Out of memory"); return; }
    strcpy(copy, text);
    if (match) free(source->line[index].text);
    else {
        memmove(source->line + index + 1, source->line + index, (source->count - index) * sizeof(Line));
        ++source->count;
    }
    source->line[index] = (Line){number, copy};
}

static int console_key(void)
{
    for (;;) {
        int c = pending;
        pending = -1;
        if (c < 0) {
            unsigned raw = cpm_bios(CPM_TERM_POLL, 0, 0);
            if (raw >= 256) continue;
            c = raw;
        }
        int skip = after_cr && c == '\n';
        after_cr = c == '\r';
        if (!skip) return c;
    }
}

static void check_break(void)
{
    unsigned raw = cpm_bios(CPM_TERM_POLL, 0, 0);
    if (raw == 3) { pending = -1; fail("Break"); }
    else if (raw < 256 && pending < 0) pending = raw;
}

static int console_line(char *text, unsigned size)
{
    unsigned used = 0;
    for (;;) {
        int c = console_key();
        if (c == 3) { putchar('\n'); fail("Break"); return 0; }
        if (c == '\r' || c == '\n') { text[used] = 0; putchar('\n'); return 1; }
        if ((c == 8 || c == 127) && used) {
            --used;
            fputs("\b \b", stdout);
        } else if ((c >= 32 && c < 127) || c == '\t') {
            if (used + 1 < size) { text[used++] = c; putchar(c); }
            else putchar(7);
        }
    }
}

static void close_slot(int index)
{
    if (!streams[index]) return;
    if (fclose(streams[index])) file_failure();
    streams[index] = NULL;
    stream_writes &= ~(1u << index);
}

static void clear_runtime(void)
{
    for (int i = 1; i < STREAM_MAX; ++i) close_slot(i);
    for (unsigned i = 0; i < variable_count; ++i) free(variables[i].array);
    memset(variables, 0, variable_count * sizeof *variables);
    variable_count = frame_count = 0;
    data_position = (Position){0, 0};
    data_active = 0;
}

/* Read physical records for source, validating text past Ctrl-Z so tokenized
   and damaged files cannot replace the current program. */
static int source_line(FILE *file, char *text)
{
    unsigned used = 0;
    int c;
    while ((c = fgetc(file)) != EOF && c != '\n' && c != 26) {
        if (c == '\r') {
            if (fgetc(file) != '\n') fail("Malformed CR/LF");
            break;
        }
        if ((!space(c) && (c < 32 || c > 126)) || used == LINE_MAX) {
            fail("Invalid or overlong ASCII source");
            break;
        }
        text[used++] = c;
    }
    if (c == 26) {
        while ((c = fgetc(file)) == 26 || c == 0) {}
        if (c != EOF) fail("Data after CP/M EOF");
    }
    if (ferror(file)) fail("Read error");
    text[used] = 0;
    return !error && (used || c != EOF);
}

static int valid_source(const char *text)
{
    Parser p = parse(text);
    while (p.token && p.token != BAD) {
        if (p.token == '\'' || named(&p, "REM")) return 1;
        next(&p);
    }
    return p.token != BAD;
}

static void load_program(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) { file_failure(); return; }
    char line[LINE_MAX + 1];
    while (source_line(file, line)) {
        const char *text = line;
        while (space(*text)) ++text;
        if (!*text) continue;
        unsigned number = line_number(&text);
        if (!number || !*text || !valid_source(text)) fail("Malformed numbered source");
        if (error) break;
        store_line(&staged, number, text);
    }
    if (fclose(file)) file_failure();
    if (!error) {
        clear_runtime();
        if (!error) {
            clear_program(&program);
            memcpy(program.line, staged.line, staged.count * sizeof(Line));
            program.count = staged.count;
            staged.count = 0;
        }
    }
    clear_program(&staged);
}

static void save_program(const char *path)
{
    FILE *file = fopen(path, "w");
    if (!file) { file_failure(); return; }
    for (unsigned i = 0; i < program.count && !error; ++i)
        if (fprintf(file, "%u %s\n", program.line[i].number, program.line[i].text) < 0)
            file_failure();
    if (!error && fputc(26, file) == EOF) file_failure();
    if (error) cpm_discard_output(file);
    else if (fclose(file)) file_failure();
    else puts("Saved; media synced");
}

static void print_number(FILE *file, float value)
{
    double n = value;
    if (n < 0) { fputc('-', file); n = -n; }
    else fputc(' ', file);
    if (!n) { fputs("0 ", file); return; }
    int exponent = 0;
    while (n >= 10) { n *= .1; ++exponent; }
    while (n < 1) { n *= 10; --exponent; }
    unsigned significant = (unsigned)(n * 1000000 + .5);
    if (significant >= 10000000) { significant /= 10; ++exponent; }
    char digits[8];
    snprintf(digits, sizeof digits, "%07u", significant);
    int count = 7;
    while (count > 1 && digits[count - 1] == '0') --count;
    int scientific = exponent >= 7 || exponent < -4;
    int point = scientific ? 1 : exponent + 1;
    if (point <= 0) {
        fputs("0.", file);
        for (int i = point; i < 0; ++i) fputc('0', file);
    }
    for (int i = 0; i < count || i < point; ++i) {
        if (i && i == point) fputc('.', file);
        fputc(i < count ? digits[i] : '0', file);
    }
    if (scientific) fprintf(file, "E%c%02u", exponent < 0 ? '-' : '+',
                            (unsigned)(exponent < 0 ? -exponent : exponent));
    fputc(' ', file);
}

static void print_values(Parser *p)
{
    FILE *file = stdout;
    if (p->token == '#') { file = stream(stream_number(p), 1); require(p, ','); }
    int suppress = 0;
    while (file && !error && !finished(p)) {
        Value value = expression(p, 1);
        if (!error) {
            if (value.string) fputs(value.text, file);
            else print_number(file, value.number);
        }
        suppress = take(p, ';');
        if (take(p, ',')) { fputc('\t', file); suppress = 1; }
        if (!suppress) break;
    }
    end_statement(p);
    if (file && !error && !suppress) fputc('\n', file);
    if (file && ferror(file)) file_failure();
}

static Position following(Position pos, const char *line, const char *s)
{
    while (*s && *s != ':' && *s != '\'') {
        if (*s++ == '"') { while (*s && *s != '"') ++s; if (*s) ++s; }
    }
    if (*s == ':') return (Position){pos.line, s + 1 - line};
    return (Position){pos.line == DIRECT ? END : pos.line + 1, 0};
}

static Value data_value(void)
{
    while (!data_active && (unsigned)data_position.line < program.count) {
        const char *line = program.line[data_position.line].text;
        Parser p = parse(line + data_position.offset);
        Position resume = named(&p, "REM") ? (Position){data_position.line + 1, 0} :
                          following(data_position, line, p.start);
        data_position = resume;
        if (word(&p, "DATA")) { data_active = 1; data_parser = p; }
    }
    if (!data_active) { fail("Out of DATA"); return (Value){0}; }
    Value value;
    if (data_parser.token == STRING) { value = data_parser.value; next(&data_parser); }
    else if (data_parser.token == NUMBER || data_parser.token == '-' || data_parser.token == '+')
        value = expression(&data_parser, 1);
    else {
        value = (Value){.string = 1};
        const char *start = data_parser.start, *s = start;
        while (*s && *s != ',' && *s != ':') ++s;
        const char *end = s;
        while (end > start && space(end[-1])) --end;
        if (end - start > TEXT_MAX) fail("String too long");
        else memcpy(value.text, start, end - start);
        data_parser = parse(s);
    }
    data_active = take(&data_parser, ',');
    if (!data_active) end_statement(&data_parser);
    return value;
}

static Position target_line(Parser *p)
{
    int number = integer(numeric(expression(p, 1)), 1, LINE_NUMBER_MAX);
    if (error) return (Position){END, 0};
    unsigned index = find(&program, number);
    if (index == program.count || program.line[index].number != (unsigned)number) fail("Undefined line");
    return (Position){index, 0};
}

static void push(Frame frame)
{
    if (frame_count == STACK_MAX) fail("Control stack full");
    else frames[frame_count++] = frame;
}

static Position skip_loop(Position pos)
{
    unsigned depth = 1;
    while ((unsigned)pos.line < program.count) {
        const char *line = program.line[pos.line].text;
        Parser p = parse(line + pos.offset);
        pos = named(&p, "REM") ? (Position){pos.line + 1, 0} : following(pos, line, p.start);
        if (named(&p, "FOR")) ++depth;
        if (named(&p, "NEXT") && !--depth) return pos;
    }
    fail("FOR without NEXT");
    return (Position){END, 0};
}

static void open_stream(Parser *p)
{
    Value first = expression(p, 1);
    Value path = {0}, mode = {0};
    int slot = 0;
    if (word(p, "FOR")) {
        path = first;
        mode.string = 1;
        if (word(p, "INPUT")) strcpy(mode.text, "I");
        else if (word(p, "OUTPUT")) strcpy(mode.text, "O");
        else fail("Expected INPUT or OUTPUT");
        if (!word(p, "AS")) fail("Expected AS");
        slot = stream_number(p);
    } else {
        /* Microsoft BASIC's OPEN "I" or "O", #file, "name". */
        mode = first;
        require(p, ',');
        slot = stream_number(p);
        require(p, ',');
        path = expression(p, 1);
    }
    end_statement(p);
    if (error) return;
    int writing = mode.string && upper(mode.text[0]) == 'O';
    if (!path.string || !mode.string || strlen(mode.text) != 1 ||
        (!writing && upper(mode.text[0]) != 'I') ||
        streams[slot]) { fail("Bad file mode or number"); return; }
    streams[slot] = fopen(path.text, writing ? "w" : "r");
    if (!streams[slot]) file_failure();
    else if (writing) stream_writes |= 1u << slot;
}

static void input_statement(Parser *p, int line_input)
{
    FILE *file = stdin;
    if (line_input && p->token == '#') {
        file = stream(stream_number(p), 0);
        require(p, ',');
    }
    Variable *v = variable(p);
    Value *target = subscript(p, v);
    end_statement(p);
    if (error || !file || !target) return;
    char text[LINE_MAX + 1];
    if (file == stdin) {
        fputs("? ", stdout);
        if (!console_line(text, sizeof text)) return;
    } else {
        if (!fgets(text, sizeof text, file)) { fail(ferror(file) ? "Read error" : "End of file"); return; }
        char *end = strchr(text, '\n');
        if (end) *end = 0;
        else if (!feof(file)) { fail("Input line too long"); return; }
    }
    if (target->string) {
        if (strlen(text) > TEXT_MAX) fail("String too long");
        else strcpy(target->text, text);
    } else if (line_input) fail("Type mismatch");
    else {
        Parser input = parse(text);
        Value value = expression(&input, 1);
        end_statement(&input);
        assign(v, target, value);
    }
}

static void execute(const char *direct)
{
    Position pos = {DIRECT, 0};
    stopped = 0;
    frame_count = 0;
    while (!error && !stopped && pos.line != END &&
           (pos.line == DIRECT || (unsigned)pos.line < program.count)) {
        const char *line = pos.line == DIRECT ? direct : program.line[pos.line].text;
        Parser p = parse(line + pos.offset);
        Position resume = following(pos, line, p.start);
        if (pos.line != DIRECT) check_break();
        if (error) break;
        if (word(&p, "PRINT") || take(&p, '?')) print_values(&p);
        else if (word(&p, "IF")) {
            float condition = numeric(expression(&p, 1));
            if (!word(&p, "THEN")) fail("Expected THEN");
            if (condition && !error) {
                if (p.token == NUMBER) { resume = target_line(&p); end_statement(&p); }
                else resume = (Position){pos.line, p.start - line};
            } else resume = (Position){pos.line == DIRECT ? END : pos.line + 1, 0};
        } else if (word(&p, "GOTO")) {
            resume = target_line(&p);
            end_statement(&p);
        } else if (word(&p, "GOSUB")) {
            Position target = target_line(&p);
            end_statement(&p);
            if (!error) { push((Frame){.subroutine = 1, .resume = resume}); resume = target; }
        } else if (word(&p, "RETURN")) {
            end_statement(&p);
            while (frame_count && !frames[frame_count - 1].subroutine) --frame_count;
            if (!frame_count) fail("RETURN without GOSUB");
            else resume = frames[--frame_count].resume;
        } else if (word(&p, "FOR")) {
            Variable *v = variable(&p);
            require(&p, '=');
            float first = numeric(expression(&p, 1));
            if (!word(&p, "TO")) fail("Expected TO");
            float limit = numeric(expression(&p, 1));
            float step = word(&p, "STEP") ? numeric(expression(&p, 1)) : 1;
            end_statement(&p);
            if (!error && (pos.line == DIRECT || v->scalar.string)) fail("Invalid FOR variable or mode");
            if (!error) {
                v->scalar.number = converted(v, first);
                limit = converted(v, limit);
                step = converted(v, step);
                if (step && (step > 0 ? v->scalar.number > limit : v->scalar.number < limit))
                    resume = skip_loop(resume);
                else push((Frame){.resume = resume, .variable = v, .limit = limit, .step = step});
            }
        } else if (word(&p, "NEXT")) {
            Variable *v = p.token == NAME ? variable(&p) : NULL;
            end_statement(&p);
            while (v && frame_count && !frames[frame_count - 1].subroutine &&
                   frames[frame_count - 1].variable != v) --frame_count;
            if (!frame_count || frames[frame_count - 1].subroutine) fail("NEXT without FOR");
            else {
                Frame *frame = &frames[frame_count - 1];
                float next_value = checked((double)frame->variable->scalar.number + frame->step);
                frame->variable->scalar.number = converted(frame->variable, next_value);
                if (!frame->step || (frame->step > 0 ? next_value <= frame->limit : next_value >= frame->limit))
                    resume = frame->resume;
                else --frame_count;
            }
        } else if (word(&p, "DIM")) {
            Variable *v = variable(&p);
            require(&p, '(');
            int last = integer(numeric(expression(&p, 1)), 0, 4095);
            require(&p, ')');
            end_statement(&p);
            if (!error && v->array) fail("Duplicate DIM");
            if (!error) allocate(v, last);
        } else if (word(&p, "READ")) {
            do {
                Variable *v = variable(&p);
                Value *item = subscript(&p, v);
                if (!error) assign(v, item, data_value());
            } while (!error && take(&p, ','));
            end_statement(&p);
        } else if (word(&p, "RESTORE")) {
            data_position = p.token == NUMBER ? target_line(&p) : (Position){0, 0};
            data_active = 0;
            end_statement(&p);
        } else if (word(&p, "INPUT")) input_statement(&p, 0);
        else if (word(&p, "LINE")) {
            if (!word(&p, "INPUT")) fail("Expected INPUT");
            else input_statement(&p, 1);
        } else if (word(&p, "OPEN")) open_stream(&p);
        else if (word(&p, "CLOSE")) {
            if (finished(&p)) for (int i = 1; i < STREAM_MAX; ++i) close_slot(i);
            else {
                int slot = stream_number(&p);
                end_statement(&p);
                if (!error) close_slot(slot);
            }
        } else if (word(&p, "LIST")) {
            end_statement(&p);
            for (unsigned i = 0; i < program.count && !error; ++i) {
                check_break();
                if (!error) printf("%u %s\n", program.line[i].number, program.line[i].text);
            }
        } else if (word(&p, "RUN")) {
            resume = finished(&p) ? (Position){0, 0} : target_line(&p);
            end_statement(&p);
            if (!error) clear_runtime();
        } else if (word(&p, "NEW")) {
            end_statement(&p);
            if (!error) { clear_runtime(); if (!error) clear_program(&program); stopped = 1; }
        } else if (named(&p, "LOAD") || named(&p, "SAVE")) {
            int saving = word(&p, "SAVE");
            if (!saving) next(&p);
            Value path = expression(&p, 1);
            if (saving && take(&p, ',') && !word(&p, "A")) fail("Expected ,A");
            end_statement(&p);
            if (!path.string) fail("Expected filename");
            if (!error && saving) save_program(path.text);
            else if (!error) { load_program(path.text); stopped = 1; }
        } else if (word(&p, "SYSTEM")) {
            end_statement(&p);
            if (!error) { clear_runtime(); if (!error) exiting = 1; stopped = 1; }
        } else if (word(&p, "STOP") || word(&p, "END")) {
            end_statement(&p);
            stopped = 1;
        } else if (p.token == '\'' || named(&p, "REM")) {
            resume = (Position){pos.line == DIRECT ? END : pos.line + 1, 0};
        } else if (!finished(&p) && !named(&p, "DATA")) {
            word(&p, "LET");
            Variable *v = variable(&p);
            Value *item = subscript(&p, v);
            require(&p, '=');
            Value value = expression(&p, 1);
            end_statement(&p);
            assign(v, item, value);
        }
        if (error && pos.line >= 0 && (unsigned)pos.line < program.count)
            printf("%s in %u\n", error, program.line[pos.line].number);
        else if (error) puts(error);
        if (error) return;
        pos = resume;
    }
    if (error) {
        if (pos.line >= 0 && (unsigned)pos.line < program.count) printf("%s in %u\n", error, program.line[pos.line].number);
        else puts(error);
    }
}

int main(int argc, char **argv)
{
    if (argc > 2) { puts("Use BASIC [drive:program.bas]"); return 1; }
    if (cpm_bios(CPM_TERM_RAW, CPM_TERM_RAW_VERSION, 1)) {
        puts("BASIC requires the CP/M-ARM raw console service");
        return 1;
    }
    puts("CP/M-ARM BASIC");
    if (argc == 2) {
        load_program(argv[1]);
        if (error) puts(error);
        else execute("RUN");
    }
    char line[LINE_MAX + 1];
    while (!exiting) {
        error = NULL;
        puts("Ok");
        if (!console_line(line, sizeof line)) { puts(error); continue; }
        const char *body = line;
        while (space(*body)) ++body;
        if (digit(*body)) {
            unsigned number = line_number(&body);
            if (!error && *body && !valid_source(body)) fail("Malformed source");
            if (!error) store_line(&program, number, body);
            if (error) puts(error);
            data_position = (Position){0, 0};
            data_active = 0;
        } else execute(body);
    }
    clear_program(&program);
    cpm_bios(CPM_TERM_RAW, CPM_TERM_RAW_VERSION, 0);
    return 0;
}
