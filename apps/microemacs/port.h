/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MICROEMACS_CPM_PORT_H
#define MICROEMACS_CPM_PORT_H

#define ME_LINE_LIMIT 8192
int me_setup(int *argc, char **argv);
int me_key(void);
int me_name(const char *input, char *output);
void mlwrite(const char *format, ...);
int getkey(void);
int getctl(void);
int readin(char *name, int lockflag);
int ifile(char *name);
int writeout(char *name);
int ffropen(char *name);
int ffclose(void);

#endif
