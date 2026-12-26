; SPDX-License-Identifier: GPL-3.0-or-later
        org     0100h
        ld      c,9
        ld      de,message
        call    0005h
        ld      c,0
        call    0005h
halt:   jr      halt
message:
        db      'Hello, DAVID',13,10,'$'
