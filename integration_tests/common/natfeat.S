/*
 * natfeat.S - NatFeats detection/calling and safe Line-A initialisation
 *
 * The NatFeats interface uses two reserved illegal opcodes (0x7300 and
 * 0x7301) that emulators such as Hatari and ARAnyM implement.  On a
 * real machine they raise an illegal instruction exception, which the
 * detection routine catches.  This cannot be written in C, hence this
 * small assembler module (detection technique as used by EmuTOS itself,
 * bios/natfeat.S).
 *
 * ALL routines in this file must be executed in SUPERVISOR mode
 * (wrap them with Supexec()), because they modify exception vectors
 * and/or execute privileged NatFeats opcodes.
 *
 * FireBee note: on ColdFire the 0x73xx NatFeats opcodes conflict with
 * the mvs instruction and the 68k-style code below cannot be executed;
 * this whole module is therefore compiled out for ColdFire builds and
 * C stubs in sysinfo.c take its place, so no code from this file ever
 * runs on the FireBee (and the affected test cases are skipped with a
 * documented reason).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#ifndef __mcoldfire__

        .globl  _nf_detect
        .globl  _nf_id
        .globl  _nf_call
        .globl  _la_init_safe
        .globl  _la_init_base
        .globl  _la_init_fonts
        .globl  _la_init_funcs

        .equ    vec_illegal, 0x10       | illegal instruction vector
        .equ    vec_linea,   0x28       | line 1010 emulator vector

        .text

/*
 * long nf_detect(void)
 *
 * returns 1 if the NatFeats interface answered, 0 otherwise.
 * Supervisor mode only.
 */
_nf_detect:
        moveq   #0,d0                   | assume no NatFeats
        move.l  sp,a1                   | save stack pointer
        move.l  vec_illegal,a0          | save illegal instruction vector
        move.l  #nf_fail,vec_illegal
        pea     nf_version_name
        subq.l  #4,sp                   | dummy return address slot
        .dc.w   0x7300                  | NATFEAT_ID opcode
        tst.l   d0
        jeq     nf_fail
        moveq   #1,d0                   | NatFeats detected
nf_fail:
        move.l  a1,sp                   | restore stack pointer
        move.l  a0,vec_illegal          | restore vector
        rts

/*
 * long nf_id(const char *name)   - NATFEAT_ID, C calling convention
 * long nf_call(long id, ...)     - NATFEAT_CALL, C calling convention
 *
 * only call these after nf_detect() returned 1.  Supervisor mode only.
 */
_nf_id:
        .dc.w   0x7300
        rts
_nf_call:
        .dc.w   0x7301
        rts

/*
 * long la_init_safe(void)
 *
 * Executes the Line-A initialisation opcode and stores the three
 * returned pointers (variable base, system font headers, function
 * vectors) into la_init_base/fonts/funcs.  Returns 1 on success, 0
 * if the Line-A exception vector is not installed.
 *
 * The Line-A opcodes are dispatched THROUGH the line 1010 exception
 * vector (0x28), so the vector cannot be hooked as a guard; instead
 * we verify that a handler is installed and call the opcode directly
 * (every TOS, including EmuTOS, installs a Line-A handler).
 *
 * Supervisor mode only.
 */
_la_init_safe:
        movem.l d2-d3/a2-a5,-(sp)
        moveq   #0,d3                   | assume failure
        move.l  vec_linea,d0            | is a Line-A handler installed?
        jeq     la_fail
        .dc.w   0xA000                  | Line-A init
        move.l  a0,_la_init_base        | a0 -> Line-A variables
        move.l  a1,_la_init_fonts       | a1 -> system font headers
        move.l  a2,_la_init_funcs       | a2 -> Line-A function vectors
        moveq   #1,d3
la_fail:
        move.l  d3,d0
        movem.l (sp)+,d2-d3/a2-a5
        rts

nf_version_name:
        .ascii  "NF_VERSION\0"
        .even

        .bss
        .even
_la_init_base:
        .ds.l   1
_la_init_fonts:
        .ds.l   1
_la_init_funcs:
        .ds.l   1

#endif  /* !__mcoldfire__ */
