/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <locale.h>
#include <string.h>

char *setlocale(int category, const char *name)
{
    if (category < LC_ALL || category > LC_MESSAGES) return NULL;
    if (!name || !*name || !strcmp(name, "C") || !strcmp(name, "POSIX"))
        return "C";
    return NULL;
}

struct lconv *localeconv(void)
{
    enum { unspecified = (char)-1 < 0 ? 127 : 255 };
    static struct lconv c_locale = {
        .decimal_point = ".", .thousands_sep = "", .grouping = "",
        .int_curr_symbol = "", .currency_symbol = "", .mon_decimal_point = "",
        .mon_thousands_sep = "", .mon_grouping = "", .positive_sign = "", .negative_sign = "",
        .int_frac_digits = unspecified, .frac_digits = unspecified,
        .p_cs_precedes = unspecified, .p_sep_by_space = unspecified,
        .n_cs_precedes = unspecified, .n_sep_by_space = unspecified,
        .p_sign_posn = unspecified, .n_sign_posn = unspecified,
        .int_p_cs_precedes = unspecified, .int_p_sep_by_space = unspecified,
        .int_n_cs_precedes = unspecified, .int_n_sep_by_space = unspecified,
        .int_p_sign_posn = unspecified, .int_n_sign_posn = unspecified,
    };
    return &c_locale;
}

int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isblank(int c) { return c == ' ' || c == '\t'; }
int iscntrl(int c) { return (c >= 0 && c < ' ') || c == 127; }
int isgraph(int c) { return c > ' ' && c <= '~'; }
int isprint(int c) { return c >= ' ' && c <= '~'; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isxdigit(int c)
{
    c = tolower(c);
    return isdigit(c) || (c >= 'a' && c <= 'f');
}
int tolower(int c) { return isupper(c) ? c + ('a' - 'A') : c; }
int toupper(int c) { return islower(c) ? c - ('a' - 'A') : c; }
