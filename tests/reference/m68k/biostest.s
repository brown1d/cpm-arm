* SPDX-License-Identifier: GPL-3.0-or-later
        .text
        move.w  #50,d0
        move.l  #bpb,d1
        trap    #2
        move.w  #0,d0
        trap    #2
halt:   bra.s   halt

        .even
bpb:    .dc.w   4
        .dc.l   $42,0
        .end
