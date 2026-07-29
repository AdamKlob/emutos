/*
 * t_linea.c - integration tests for the Line-A interface
 *
 * Tests the undocumented-but-stable Line-A opcodes: $A000 (init),
 * $A001 (put pixel), $A002 (get pixel), $A004 (horizontal line),
 * $A005 (filled rectangle), $A009/$A00A (show/hide mouse), and the
 * documented Line-A variable block (positive and negative offsets).
 *
 * The Line-A opcodes are 68000 instruction-trap based and can only be
 * invoked from assembler; the small wrappers below use inline asm with
 * the registers d0-d2/a0-a2 declared clobbered, as Line-A routines may
 * destroy them.
 *
 * Every drawing case saves the original screen content it touches and
 * restores it afterwards (teardown).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include "testfw.h"

/* our private VDI-style parameter arrays for Line-A calls */
static short l_contrl[12], l_intin[16], l_ptsin[16];
static short l_intout[16], l_ptsout[16];

/* saved original array pointers from the Line-A variable block */
static long sv_contrl, sv_intin, sv_ptsin, sv_intout, sv_ptsout;

/* SETUP helper: point the Line-A parameter block at our arrays */
static void la_use_own_arrays(void)
{
    sv_contrl = LA_L(LA_CONTRL);
    sv_intin  = LA_L(LA_INTIN);
    sv_ptsin  = LA_L(LA_PTSIN);
    sv_intout = LA_L(LA_INTOUT);
    sv_ptsout = LA_L(LA_PTSOUT);
    LA_L(LA_CONTRL) = (long)l_contrl;
    LA_L(LA_INTIN)  = (long)l_intin;
    LA_L(LA_PTSIN)  = (long)l_ptsin;
    LA_L(LA_INTOUT) = (long)l_intout;
    LA_L(LA_PTSOUT) = (long)l_ptsout;
}

/* TEARDOWN helper: restore the original parameter block pointers */
static void la_restore_arrays(void)
{
    LA_L(LA_CONTRL) = sv_contrl;
    LA_L(LA_INTIN)  = sv_intin;
    LA_L(LA_PTSIN)  = sv_ptsin;
    LA_L(LA_INTOUT) = sv_intout;
    LA_L(LA_PTSOUT) = sv_ptsout;
}

#define LA_CLOBBERS "d0", "d1", "d2", "a0", "a1", "a2", "memory", "cc"

/* On ColdFire the standard 0xA00x opcodes conflict with valid MAC
 * instructions; EmuTOS accepts 0xA92x as the Line-A opcodes there
 * (see bios/linea.S). */
#ifdef __mcoldfire__
#define LA_OPCODE(n) ".dc.w 0xA92" #n
#else
#define LA_OPCODE(n) ".dc.w 0xA00" #n
#endif

/* $A001 put pixel: INTIN[0] = colour, PTSIN[0/1] = x/y */
static void la_putpixel(int x, int y, int colour)
{
    l_intin[0] = (short)colour;
    l_ptsin[0] = (short)x;
    l_ptsin[1] = (short)y;
    __asm__ volatile (LA_OPCODE(1) : : : LA_CLOBBERS);
}

/* $A002 get pixel: PTSIN[0/1] = x/y, returns colour in d0.w
 * (the upper word of d0 is undefined and must be masked off) */
static long la_getpixel(int x, int y)
{
    register long ret __asm__("d0");

    l_ptsin[0] = (short)x;
    l_ptsin[1] = (short)y;
    __asm__ volatile (LA_OPCODE(2)
                      : "=r"(ret)
                      : : "d1", "d2", "a0", "a1", "a2", "memory", "cc");
    return ret & 0xffffL;
}

/* $A004 horizontal line from (x1,y) to (x2,y), solid, colour c */
static void la_hline(int x1, int x2, int y, int c)
{
    static unsigned short solid = 0xffff;

    LA_W(LA_X1) = (short)x1;
    LA_W(LA_X2) = (short)x2;
    LA_W(LA_Y1) = (short)y;
    LA_W(LA_COLBIT0) = (short)(c & 1);
    LA_W(LA_COLBIT1) = (short)((c >> 1) & 1);
    LA_W(LA_COLBIT2) = (short)((c >> 2) & 1);
    LA_W(LA_COLBIT3) = (short)((c >> 3) & 1);
    LA_W(LA_WMODE) = 0;                     /* replace */
    LA_L(LA_PATPTR) = (long)&solid;
    LA_W(LA_PATMSK) = 0;
    __asm__ volatile (LA_OPCODE(4) : : : LA_CLOBBERS);
}

/* $A005 filled rectangle (x1,y1)-(x2,y2), solid, colour c */
static void la_rect(int x1, int y1, int x2, int y2, int c)
{
    static unsigned short solid = 0xffff;

    LA_W(LA_X1) = (short)x1;
    LA_W(LA_Y1) = (short)y1;
    LA_W(LA_X2) = (short)x2;
    LA_W(LA_Y2) = (short)y2;
    LA_W(LA_COLBIT0) = (short)(c & 1);
    LA_W(LA_COLBIT1) = (short)((c >> 1) & 1);
    LA_W(LA_COLBIT2) = (short)((c >> 2) & 1);
    LA_W(LA_COLBIT3) = (short)((c >> 3) & 1);
    LA_W(LA_WMODE) = 0;                     /* replace */
    LA_W(LA_CLIP) = 0;                      /* no clipping */
    LA_L(LA_PATPTR) = (long)&solid;
    LA_W(LA_PATMSK) = 0;
    LA_W(LA_MFILL) = 0;
    __asm__ volatile (LA_OPCODE(5) : : : LA_CLOBBERS);
}

/* $A009 / $A00A show/hide mouse */
static void la_showmouse(void)
{
    __asm__ volatile (LA_OPCODE(9) : : : LA_CLOBBERS);
}
static void la_hidemouse(void)
{
    __asm__ volatile (LA_OPCODE(A) : : : LA_CLOBBERS);
}

int main(int argc, char *argv[])
{
    int hz, vt, planes;
    int fails;
    int cursor_was_visible = 0;

    fw_options(argc, argv);
    fw_init("LINEA", "Line-A graphics interface "
            "(init, pixels, lines, rectangles, mouse)", NULL);

    if (!fw_si.has_linea) {
        if (fw_case("la-000", "Line-A initialisation opcode $A000 is "
                    "handled"))
            fw_skipf("this TOS does not handle the Line-A opcodes "
                     "(exception caught); Line-A tests are not applicable");
        fails = fw_done();
        Pterm(fails);
    }

    hz = LA_UW(LA_V_REZ_HZ);
    vt = LA_UW(LA_V_REZ_VT);
    planes = LA_UW(LA_VPLANES);

    /* SETUP: hide the console text cursor for the whole suite; its
     * inverted cell would corrupt the pixel verification (restored in
     * the suite teardown below) */
    cursor_was_visible = (LA_B(LA_V_STAT_0) & LA_M_CVIS) != 0;
    (void)Cconws("\033f");

    /* --------------------------------------------------------------- */
    if (fw_case("la-010", "$A000 returns valid variable/font/routine "
                "pointers")) {
        fw_chk_l(((long)fw_la_base & 1) == 0 && fw_la_base != 0,
                 "variable base pointer even and non-null",
                 (long)fw_la_base);
        fw_chk_l(((long)fw_la_fonts & 1) == 0 && fw_la_fonts != 0,
                 "font header array pointer even and non-null",
                 (long)fw_la_fonts);
        fw_chk_l(((long)fw_la_funcs & 1) == 0 && fw_la_funcs != 0,
                 "routine table pointer even and non-null",
                 (long)fw_la_funcs);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("la-020", "the Line-A variable block is consistent with "
                "the video mode")) {
        fw_chk_l(planes >= 1 && planes <= 16, "v_planes in 1..16", planes);
        fw_chk_l(hz >= 320, "V_REZ_HZ plausible", hz);
        fw_chk_l(vt >= 200, "V_REZ_VT plausible", vt);
        fw_chk_l(LA_UW(LA_BYTES_LIN) == LA_UW(LA_VWRAP),
                 "BYTES_LIN matches v_lin_wr", LA_UW(LA_BYTES_LIN));
        fw_chk_l(LA_L(LA_CONTRL) != 0, "CONTRL array pointer non-null",
                 LA_L(LA_CONTRL));
        fw_chk_l(LA_L(LA_INTIN) != 0, "INTIN array pointer non-null",
                 LA_L(LA_INTIN));
        fw_chk_l(LA_L(LA_PTSIN) != 0, "PTSIN array pointer non-null",
                 LA_L(LA_PTSIN));
        fw_chk_l(fw_si.font_h == 8 || fw_si.font_h == 16,
                 "console font height is 8 or 16", fw_si.font_h);
        fw_end();
    }

    if (planes > 8) {
        if (fw_case("la-030", "pixel operations (skipped in non-planar "
                    "modes)"))
            fw_skipf("video mode with %d planes: Line-A colour-bit "
                     "drawing semantics are only defined for planar "
                     "modes", planes);
        fails = fw_done();
        Pterm(fails);
    }

    /* --------------------------------------------------------------- */
    if (fw_case("la-030", "$A001/$A002 put pixel / get pixel round-trip "
                "(original pixel restored)")) {
        int x = 5, y = vt - 5;
        long orig, got;

        /* SETUP: redirect the parameter block to our arrays and save
         * the original pixel */
        la_use_own_arrays();
        orig = la_getpixel(x, y);

        la_putpixel(x, y, 1);
        got = la_getpixel(x, y);
        fw_chk_l(got == 1, "pixel reads back as colour 1", got);
        la_putpixel(x, y, 0);
        got = la_getpixel(x, y);
        fw_chk_l(got == 0, "pixel reads back as colour 0", got);

        /* TEARDOWN: restore the original pixel and parameter block */
        la_putpixel(x, y, (int)orig);
        la_restore_arrays();
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("la-040", "$A004 draws a horizontal line (verified per "
                "pixel, then erased)")) {
        int y = vt - 8, x;
        int ok = 1;

        /* SETUP: use our own parameter arrays */
        la_use_own_arrays();

        la_hline(10, 50, y, 1);
        for (x = 10; x <= 50; x++)
            if (la_getpixel(x, y) != 1)
                ok = 0;
        fw_chk(ok, "all pixels of the line have colour 1");
        fw_chk_l(la_getpixel(9, y) == 0,
                 "pixel left of the line untouched", la_getpixel(9, y));
        fw_chk_l(la_getpixel(51, y) == 0,
                 "pixel right of the line untouched", la_getpixel(51, y));

        /* TEARDOWN: erase the line and restore the parameter block */
        la_hline(10, 50, y, 0);
        la_restore_arrays();
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("la-050", "$A005 fills a rectangle (verified by corner "
                "and centre pixels, then erased)")) {
        int x1 = 20, y1 = vt - 40, x2 = 60, y2 = vt - 20;

        /* SETUP: use our own parameter arrays */
        la_use_own_arrays();

        la_rect(x1, y1, x2, y2, 1);
        fw_chk_l(la_getpixel(x1, y1) == 1, "top-left corner set",
                 la_getpixel(x1, y1));
        fw_chk_l(la_getpixel(x2, y2) == 1, "bottom-right corner set",
                 la_getpixel(x2, y2));
        fw_chk_l(la_getpixel((x1 + x2) / 2, (y1 + y2) / 2) == 1,
                 "centre pixel set", 0);
        fw_chk_l(la_getpixel(x1 - 1, y1) == 0, "pixel outside untouched",
                 la_getpixel(x1 - 1, y1));

        /* TEARDOWN: erase the rectangle and restore the block */
        la_rect(x1, y1, x2, y2, 0);
        fw_chk_l(la_getpixel((x1 + x2) / 2, (y1 + y2) / 2) == 0,
                 "rectangle erased again", 0);
        la_restore_arrays();
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("la-060", "$A009/$A00A show and hide the mouse cursor "
                "(HIDE_CNT bookkeeping; state restored)")) {
        /* the hide counter lives at the documented offset -598 */
        int hide0 = LA_W(-598);
        int hide1, hide2;

        la_hidemouse();
        hide1 = LA_W(-598);
        fw_chk_l(hide1 == hide0 + 1, "hide increments HIDE_CNT", hide1);
        /* TEARDOWN: rebalance with a show call */
        la_showmouse();
        hide2 = LA_W(-598);
        fw_chk_l(hide2 == hide0, "show restores HIDE_CNT", hide2);
        fw_end();
    }

    /* TEARDOWN: restore the console cursor visibility */
    if (cursor_was_visible)
        (void)Cconws("\033e");

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
