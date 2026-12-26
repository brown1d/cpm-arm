/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "DEMO.H"
int sample_divide(const struct sample_value *value, int denominator)
{
    return value->number / denominator;
}
