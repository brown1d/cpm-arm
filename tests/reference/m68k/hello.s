* SPDX-License-Identifier: GPL-3.0-or-later
        .text
        move.w  #9,d0
        move.l  #message,d1
        trap    #2
        move.w  #0,d0
        trap    #2
halt:   bra.s   halt
message:
        .dc.b   'Hello, DAVID',13,10,'$'
        .even
        .end
