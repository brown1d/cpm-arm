/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"

void app_main(void *basepage)
{
    const char *text = utility_start(basepage);
    if (*skip_spaces(text)) {
        report("SYNC", "use SYNC without arguments");
        return;
    }
    const char *error = media_sync();
    report("SYNC", error ? error : "media synced");
}
