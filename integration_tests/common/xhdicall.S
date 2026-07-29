/*
 * xhdicall.S - XHDI dispatcher call shim
 *
 * Invokes an XHDI dispatcher with the XHDI (word-packed, cdecl-like)
 * stack layout.  GCC pushes even prototyped 16 bit arguments as 32
 * bit values, so the XHDI argument block is prepared byte-exactly in
 * C (m68k structs are 2-byte aligned, matching the XHDI layout) and
 * this shim copies it onto the stack before calling the dispatcher.
 *
 * This code is ColdFire-compatible (needed for the FireBee build).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

        .globl  _xhdi_call

        .text

/*
 * long xhdi_call(void *vec, const void *args)
 *
 * A fixed 24 bytes are copied - the size of the largest XHDI
 * argument frame used by the tests; callers must provide a block at
 * least that big.
 *
 * The XHDI specification requires supervisor mode - wrap calls with
 * Supexec().
 */
_xhdi_call:
        lea     -16(sp),sp
        movem.l d2-d3/a2-a3,(sp)        | save callee-saved registers
        move.l  20(sp),a0               | XHDI dispatcher
        move.l  24(sp),a1               | prepared argument block
        lea     -24(sp),sp              | room for the XHDI arguments
        move.l  sp,a2
        moveq   #6,d0                   | copy 6 longwords = 24 bytes
xh_copy:
        move.l  (a1)+,(a2)+
        subq.l  #1,d0
        jne     xh_copy
        jsr     (a0)                    | call the XHDI dispatcher
        lea     24(sp),sp
        movem.l (sp),d2-d3/a2-a3
        lea     16(sp),sp
        rts
