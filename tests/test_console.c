// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../apps/console_echo.h"
#include "../bios/console.h"
#include "../bios/console_backend.h"

struct fixture {
    const unsigned char *input;
    size_t length;
    size_t next;
    char output[256];
    size_t written;
    unsigned idle_reads;
};

static int read_byte(void *context)
{
    struct fixture *fixture = context;
    if (fixture->idle_reads) {
        --fixture->idle_reads;
        return -1;
    }
    if (fixture->next == fixture->length)
        return -1;
    return fixture->input[fixture->next++];
}

static void write_byte(void *context, unsigned char byte)
{
    struct fixture *fixture = context;
    assert(fixture->written < sizeof(fixture->output));
    fixture->output[fixture->written++] = (char)byte;
}

static void test_input(void)
{
    const unsigned char input[] = {0, 0xff, '\r', '\n', '\n', 0x7f, 3, 'x', 'x'};
    struct fixture fixture = {.input = input};
    cpm_console_bind(read_byte, write_byte, &fixture);
    assert(!cpm_console_status());

    fixture.length = 3;
    assert(cpm_console_status());
    assert(cpm_console_status());
    assert(fixture.next == 1);
    assert(cpm_console_getchar() == 0);
    assert(cpm_console_getchar() == 0xff);
    assert(cpm_console_getchar() == '\r');
    assert(!cpm_console_status());

    fixture.length = sizeof(input);
    assert(cpm_console_getchar() == '\r');
    assert(cpm_console_getchar() == '\b');
    assert(cpm_console_getchar() == 3);
    assert(cpm_console_getchar() == 'x');
    assert(cpm_console_getchar() == 'x');
    assert(!cpm_console_status());
    assert(fixture.written == 0);

    fixture.next = 7;
    fixture.idle_reads = 2;
    assert(cpm_console_getchar() == 'x');
    assert(fixture.idle_reads == 0);
}

static void test_echo(void)
{
    static const unsigned char input[] = "\bAX\x7f" "B\r\nrepeat\003\bZ\n";
    static const char expected[] = "AX\b \bB\r\nrepeat^C\r\nZ\r\n";
    struct fixture fixture = {.input = input, .length = sizeof(input) - 1};
    unsigned column = 0;
    cpm_console_bind(read_byte, write_byte, &fixture);
    while (cpm_console_status())
        cpm_echo_step(&column);

    assert(fixture.written == sizeof(expected) - 1);
    assert(!memcmp(fixture.output, expected, fixture.written));
    assert(column == 0);
}

static void test_echo_line_limit(void)
{
    unsigned char input[66];
    memset(input, 'a', 64);
    input[64] = '\b';
    input[65] = 'b';
    struct fixture fixture = {.input = input, .length = sizeof(input)};
    unsigned column = 0;
    cpm_console_bind(read_byte, write_byte, &fixture);
    while (cpm_console_status())
        cpm_echo_step(&column);

    assert(column == 63);
    assert(fixture.written == 67);
    assert(!memcmp(fixture.output, input, 63));
    assert(!memcmp(fixture.output + 63, "\b \bb", 4));
}

int main(void)
{
    test_input();
    test_echo();
    test_echo_line_limit();
    puts("PASS host console");
}
