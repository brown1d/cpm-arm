; SPDX-License-Identifier: GPL-3.0-or-later
        org     0100h
        ld      c,42h
        call    conout
        ld      c,0
        call    0005h
halt:   jr      halt

conout:
        ld      hl,(0001h)      ; WBOOT is entry 1 of the BIOS jump table.
        ld      de,9
        add     hl,de           ; CONOUT is entry 4.
        jp      (hl)
