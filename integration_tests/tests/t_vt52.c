/*
 * t_vt52.c - integration tests for the VT-52 console emulation
 *
 * Tests the VT-52 escape sequences of the TOS console (BIOS console
 * output through GEMDOS Cconout/Cconws).  Results are verified
 * objectively by reading the documented Line-A console variables
 * (cursor position, colours, status) and by inspecting the screen
 * memory at Logbase().
 *
 * Font height coverage: the console font is selected by the OS from
 * the screen resolution (8x8 in ST low/medium, 8x16 in monochrome and
 * high resolutions).  The suite tests the height that is active and
 * skips (with a documented reason) the case for the other height; run
 * the suite once in a low/medium resolution and once in a high/mono
 * resolution to obtain both (the Hatari runner script does this
 * automatically).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <string.h>
#include "testfw.h"

#define ESC "\033"

static unsigned char *screen;       /* Logbase() */
static int planes, bytes_lin, cel_ht, cel_wr, cel_mx, cel_my;

static void vt(const char *s)
{
    (void)Cconws(s);
}

/* position the cursor with ESC Y (row/column are 0-based) */
static void vt_goto(int row, int col)
{
    Cconout(27);
    Cconout('Y');
    Cconout(32 + row);
    Cconout(32 + col);
}

/* sum of all bytes of the character cell at text position (cx,cy);
 * 0 means the cell is blank (background colour index 0) */
static unsigned long cell_sum(int cx, int cy)
{
    unsigned char *base = screen + (long)cy * cel_wr
                        + (long)(cx >> 1) * (2 * planes) + (cx & 1);
    unsigned long sum = 0;
    int line, plane;

    for (line = 0; line < cel_ht; line++)
        for (plane = 0; plane < planes; plane++)
            sum += base[(long)line * bytes_lin + plane * 2];
    return sum;
}

/* copy the raw bytes of a character cell (for glyph comparisons) */
static void cell_copy(int cx, int cy, unsigned char *dst)
{
    unsigned char *base = screen + (long)cy * cel_wr
                        + (long)(cx >> 1) * (2 * planes) + (cx & 1);
    int line, plane;

    for (line = 0; line < cel_ht; line++)
        for (plane = 0; plane < planes; plane++)
            *dst++ = base[(long)line * bytes_lin + plane * 2];
}

/* sum of a byte range of the screen */
static unsigned long screen_sum(long from, long len)
{
    unsigned char *p = screen + from;
    unsigned long sum = 0;

    while (len--)
        sum += *p++;
    return sum;
}

static int cur_x(void) { return LA_UW(LA_V_CUR_CX); }
static int cur_y(void) { return LA_UW(LA_V_CUR_CY); }

int main(int argc, char *argv[])
{
    unsigned char glyph[16 * 8], glyph2[16 * 8];
    long scrsize;
    int fgsave, bgsave;
    int cursor_was_visible = 0;

    fw_options(argc, argv);
    fw_init("VT52",
            "VT-52 console emulation (escape sequences, cursor, scrolling)",
            NULL);

    if (!fw_si.has_linea) {
        if (fw_case("vt52-000", "Line-A availability (needed to verify "
                    "the console state objectively)"))
            fw_skipf("Line-A interface not available on this system; "
                     "the VT-52 suite cannot verify results");
        Pterm(fw_done());
    }

    screen = (unsigned char *)Logbase();
    planes = LA_UW(LA_VPLANES);
    bytes_lin = LA_UW(LA_BYTES_LIN);
    cel_ht = LA_UW(LA_V_CEL_HT);
    cel_wr = LA_UW(LA_V_CEL_WR);
    cel_mx = LA_UW(LA_V_CEL_MX);
    cel_my = LA_UW(LA_V_CEL_MY);
    scrsize = (long)bytes_lin * LA_UW(LA_V_REZ_VT);

    fw_logf("console: %dx%d cells, cell height %d, %d planes, screen %p",
            cel_mx + 1, cel_my + 1, cel_ht, planes, screen);

    /* SETUP: hide the text cursor for the whole suite; its inverted
     * cell would corrupt the screen-content verification (restored in
     * the suite teardown at the end) */
    cursor_was_visible = (LA_B(LA_V_STAT_0) & LA_M_CVIS) != 0;
    vt(ESC "f");

    if (planes > 8) {
        if (fw_case("vt52-000", "planar screen layout (needed for cell "
                    "content verification)"))
            fw_skipf("non-planar video mode (%d bits/pixel) not supported "
                     "by the verification helpers", planes);
        Pterm(fw_done());
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-010", "ESC E clears the screen and homes the "
                "cursor")) {
        vt("filling" ESC "E");              /* SETUP+ACTION: dirty, clear */
        fw_chk(screen_sum(0, scrsize) == 0,
               "screen memory all zero after ESC E");
        fw_chk_l(cur_x() == 0, "cursor column is 0", cur_x());
        fw_chk_l(cur_y() == 0, "cursor row is 0", cur_y());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-020", "ESC Y positions the cursor (row 5, column "
                "10)")) {
        vt(ESC "E");                            /* SETUP: known state */
        vt_goto(5, 10);
        fw_chk_l(cur_x() == 10, "cursor column is 10", cur_x());
        fw_chk_l(cur_y() == 5, "cursor row is 5", cur_y());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-030", "ESC H homes the cursor")) {
        vt(ESC "E");                            /* SETUP: known state */
        vt_goto(3, 3);
        vt(ESC "H");
        fw_chk(cur_x() == 0 && cur_y() == 0, "cursor at (0,0) after ESC H");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-040", "ESC A/B/C/D move the cursor up/down/right/"
                "left and clamp at the screen edges")) {
        vt(ESC "E");                            /* SETUP: known state */
        vt_goto(5, 5);
        vt(ESC "C");                            /* right */
        fw_chk(cur_x() == 6 && cur_y() == 5, "ESC C moved right");
        vt(ESC "D");                            /* left */
        fw_chk(cur_x() == 5 && cur_y() == 5, "ESC D moved left");
        vt(ESC "A");                            /* up */
        fw_chk(cur_x() == 5 && cur_y() == 4, "ESC A moved up");
        vt(ESC "B");                            /* down */
        fw_chk(cur_x() == 5 && cur_y() == 5, "ESC B moved down");
        vt(ESC "H" ESC "A" ESC "D");            /* clamp at top left */
        fw_chk(cur_x() == 0 && cur_y() == 0,
               "ESC A/D clamp at top left corner");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-050", "printable characters render pixels and "
                "advance the cursor")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        Cconout('W');
        fw_chk(cell_sum(0, 0) != 0, "cell (0,0) contains glyph pixels");
        fw_chk_l(cur_x() == 1, "cursor advanced to column 1", cur_x());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-060", "ESC K erases from the cursor to the end of "
                "line")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        vt_goto(2, 0);
        vt("AAAAAAAAAAAAAAAAAAAA");             /* SETUP: 20 chars, row 2 */
        vt_goto(2, 10);
        vt(ESC "K");
        fw_chk(cell_sum(9, 2) != 0, "cell left of the cursor kept");
        fw_chk(cell_sum(10, 2) == 0, "cell at the cursor erased");
        fw_chk(cell_sum(15, 2) == 0, "cell right of the cursor erased");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-070", "ESC J erases from the cursor to the end of "
                "screen")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        vt_goto(3, 0);
        vt("BBBB");
        vt_goto(4, 0);
        vt("CCCC");                             /* SETUP: rows 3+4 filled */
        vt_goto(4, 0);
        vt(ESC "J");
        fw_chk(cell_sum(0, 3) != 0, "row above the cursor kept");
        fw_chk(screen_sum((long)4 * cel_wr, scrsize - (long)4 * cel_wr) == 0,
               "screen from the cursor row to the end erased");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-080", "ESC l erases the whole cursor line")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        vt_goto(2, 0);
        vt("DDDD");
        vt(ESC "l");
        fw_chk(screen_sum((long)2 * cel_wr, cel_wr) == 0,
               "row 2 fully erased");
        fw_chk_l(cur_x() == 0, "cursor moved to column 0", cur_x());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-090", "ESC j / ESC k save and restore the cursor "
                "position")) {
        vt(ESC "E");                            /* SETUP: known state */
        vt_goto(7, 12);
        vt(ESC "j");                            /* save */
        vt_goto(1, 1);
        vt(ESC "k");                            /* restore */
        fw_chk(cur_x() == 12 && cur_y() == 7, "cursor restored to (12,7)");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-100", "ESC b / ESC c set the character colours "
                "(verified through Line-A v_col_fg/v_col_bg)")) {
        /* SETUP: remember the original colours for the teardown */
        fgsave = LA_W(LA_V_COL_FG);
        bgsave = LA_W(LA_V_COL_BG);
        Cconout(27); Cconout('b'); Cconout(32 + 1);     /* foreground 1 */
        Cconout(27); Cconout('c'); Cconout(32 + 0);     /* background 0 */
        fw_chk_l(LA_W(LA_V_COL_FG) == 1, "v_col_fg is 1",
                 LA_W(LA_V_COL_FG));
        fw_chk_l(LA_W(LA_V_COL_BG) == 0, "v_col_bg is 0",
                 LA_W(LA_V_COL_BG));
        /* TEARDOWN: restore the original console colours */
        Cconout(27); Cconout('b'); Cconout(32 + fgsave);
        Cconout(27); Cconout('c'); Cconout(32 + bgsave);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-110", "ESC p reverse video renders an inverted "
                "space (cell is filled), ESC q switches back")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        vt(ESC "p");
        Cconout(' ');                           /* inverted space, (0,0) */
        vt(ESC "q");                            /* TEARDOWN: reverse off */
        fw_chk(cell_sum(0, 0) != 0, "cell (0,0) filled by inverse space");
        Cconout(' ');                           /* normal space at (1,0) */
        fw_chk(cell_sum(1, 0) == 0, "cell (1,0) blank after ESC q");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-120", "ESC e / ESC f show and hide the cursor "
                "(verified through Line-A v_stat_0)")) {
        vt(ESC "e");
        fw_chk((LA_B(LA_V_STAT_0) & LA_M_CVIS) != 0,
               "cursor visible bit set after ESC e");
        vt(ESC "f");                            /* TEARDOWN: hide again */
        fw_chk((LA_B(LA_V_STAT_0) & LA_M_CVIS) == 0,
               "cursor visible bit clear after ESC f");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-130", "ESC v line wrap: printing past the last "
                "column continues on the next row")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        vt(ESC "v");                            /* SETUP: enable wrapping */
        vt_goto(2, cel_mx);                     /* last column of row 2 */
        Cconout('X');
        Cconout('Y');                           /* must wrap to row 3 */
        fw_chk_l(cur_y() == 3, "cursor wrapped to row 3", cur_y());
        fw_chk(cell_sum(0, 3) != 0, "wrapped character rendered at (0,3)");
        vt(ESC "w");                    /* TEARDOWN: wrap off (default) */
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-140", "line feed on the bottom row scrolls the "
                "screen up by one text row")) {
        vt(ESC "E");                            /* SETUP: cleared screen */
        vt_goto(1, 0);
        Cconout('M');                           /* marker glyph at (0,1) */
        cell_copy(0, 1, glyph);
        vt_goto(cel_my, 0);                     /* bottom row */
        Cconout(10);                            /* LF: scroll up */
        cell_copy(0, 0, glyph2);
        fw_chk(memcmp(glyph, glyph2, (size_t)cel_ht * planes) == 0,
               "marker glyph moved from row 1 to row 0");
        fw_chk_l(cur_y() == cel_my, "cursor stays on the bottom row",
                 cur_y());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-150", "console renders with the 8 pixel font "
                "(low/medium resolution)")) {
        if (cel_ht == 8) {
            fw_chk_l(cel_my + 1 == LA_UW(LA_V_REZ_VT) / 8,
                     "row count matches vertical resolution / 8",
                     cel_my + 1);
            fw_chk_l(cel_wr == 8 * bytes_lin,
                     "bytes per text row match 8 scan lines", cel_wr);
            fw_end();
        } else {
            fw_skipf("console uses a %d pixel font here; run the suite "
                     "in a low/medium resolution to test the 8 pixel "
                     "font", cel_ht);
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vt52-160", "console renders with the 16 pixel font "
                "(high/monochrome resolution)")) {
        if (cel_ht == 16) {
            fw_chk_l(cel_my + 1 == LA_UW(LA_V_REZ_VT) / 16,
                     "row count matches vertical resolution / 16",
                     cel_my + 1);
            fw_chk_l(cel_wr == 16 * bytes_lin,
                     "bytes per text row match 16 scan lines", cel_wr);
            fw_end();
        } else {
            fw_skipf("console uses a %d pixel font here; run the suite "
                     "in a high/monochrome resolution to test the 16 "
                     "pixel font", cel_ht);
        }
    }

    /* TEARDOWN: leave a clean screen behind for the next suite and
     * restore the cursor visibility found at suite start */
    vt(ESC "E");
    if (cursor_was_visible)
        vt(ESC "e");

    {
        int fails = fw_done();
        Pterm(fails);
        return fails;                   /* not reached */
    }
}
