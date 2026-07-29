/*
 * t_aes.c - integration tests for the AES (trap #2, application
 *           environment services)
 *
 * Tests appl_init/appl_exit, graf_handle, the desktop work area,
 * window create/open/get/close/delete, object drawing (verified
 * pixel-exactly through the VDI), objc_offset, form_center,
 * evnt_timer (measured against the 200 Hz system clock), graf_mouse
 * and shel_read.
 *
 * Font height coverage: the AES system font is selected from the
 * screen resolution (8 pixel cell height in ST low/medium, 16 pixels
 * in high resolutions).  The suite verifies the active height and
 * skips (with a documented reason) the case for the other height; run
 * the suite once in each resolution class to obtain both (the Hatari
 * runner script does this automatically).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <gem.h>
#include <string.h>
#include "testfw.h"

static short vh;                        /* VDI handle for verification */
static short gl_wchar, gl_hchar, gl_wbox, gl_hbox;
static short scr_w, scr_h;
static short wax, way, waw, wah;        /* desktop work area */

/* read the 200 Hz counter for the evnt_timer measurement */
static volatile unsigned long hz200_val;
static long hz200_super(void)
{
    hz200_val = *(volatile unsigned long *)0x4baL;
    return 0;
}
static unsigned long hz200(void)
{
    Supexec(hz200_super);
    return hz200_val;
}

static short pixel(int x, int y)
{
    short pel, idx;

    v_get_pixel(vh, (short)x, (short)y, &pel, &idx);
    return idx;
}

int main(int argc, char *argv[])
{
    short work_in[11], work_out[57];
    short i;
    int fails;
    short ap_id;

    fw_options(argc, argv);
    fw_init("AES", "AES application environment "
            "(windows, objects, forms, events)", NULL);

    /* SETUP (suite level): register with the AES; every case needs a
     * running AES (also when a single case is selected) */
    ap_id = appl_init();
    if (ap_id < 0) {
        if (fw_case("aes-010", "appl_init() registers the application"))
            fw_skipf("appl_init() failed: no AES running (started from "
                     "AUTO folder?), AES tests are not applicable");
        fails = fw_done();
        Pterm(fails);
    }

    /* SETUP (suite level): an own VDI workstation for pixel checks */
    vh = graf_handle(&gl_wchar, &gl_hchar, &gl_wbox, &gl_hbox);
    for (i = 0; i < 10; i++)
        work_in[i] = 1;
    work_in[0] = (short)(Getrez() + 2);
    work_in[10] = 2;
    v_opnvwk(work_in, &vh, work_out);
    scr_w = (short)(work_out[0] + 1);
    scr_h = (short)(work_out[1] + 1);

    /* the desktop work area is used by several cases */
    wind_get(0, WF_WORKXYWH, &wax, &way, &waw, &wah);

    /* --------------------------------------------------------------- */
    if (fw_case("aes-010", "appl_init() registers the application")) {
        fw_chk_l(ap_id >= 0, "application id is non-negative", ap_id);
        fw_chk_l(aes_global[0] != 0, "AES version in global[0] is set",
                 aes_global[0]);
        fw_logf("  info: AES version 0x%04x, ap_id %d", aes_global[0],
                ap_id);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-020", "graf_handle() reports plausible character "
                "cell metrics")) {
        fw_chk_l(gl_wchar > 0, "character width positive", gl_wchar);
        fw_chk_l(gl_hchar > 0, "character height positive", gl_hchar);
        fw_chk_l(gl_wbox >= gl_wchar, "box width >= char width", gl_wbox);
        fw_chk_l(gl_hbox >= gl_hchar, "box height >= char height",
                 gl_hbox);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-030", "the AES uses the 8 pixel system font "
                "(low/medium resolution)")) {
        if (gl_hchar == 8) {
            fw_chk_l(gl_hchar == 8, "graf_handle cell height is 8",
                     gl_hchar);
            if (fw_si.has_linea)
                fw_chk_l(LA_UW(LA_V_CEL_HT) == 8,
                         "matches the console font height",
                         LA_UW(LA_V_CEL_HT));
            fw_end();
        } else {
            fw_skipf("AES uses a %d pixel font here; run the suite in a "
                     "low/medium resolution to test the 8 pixel font",
                     gl_hchar);
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-040", "the AES uses the 16 pixel system font "
                "(high/monochrome resolution)")) {
        if (gl_hchar == 16) {
            fw_chk_l(gl_hchar == 16, "graf_handle cell height is 16",
                     gl_hchar);
            if (fw_si.has_linea)
                fw_chk_l(LA_UW(LA_V_CEL_HT) == 16,
                         "matches the console font height",
                         LA_UW(LA_V_CEL_HT));
            fw_end();
        } else {
            fw_skipf("AES uses a %d pixel font here; run the suite in a "
                     "high/monochrome resolution to test the 16 pixel "
                     "font", gl_hchar);
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-050", "wind_get(0, WF_WORKXYWH) returns the "
                "desktop work area inside the screen")) {
        fw_logf("  info: desktop work area %d,%d %dx%d", wax, way, waw,
                wah);
        fw_chk_l(wax >= 0 && way >= 0, "origin non-negative", way);
        fw_chk_l(wax + waw <= scr_w, "fits horizontally", waw);
        fw_chk_l(way + wah <= scr_h, "fits vertically", wah);
        fw_chk_l(way > 0, "menu bar occupies the top of the screen", way);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-060", "wind_create/open/get/close/delete manage a "
                "window (fully cleaned up afterwards)")) {
        short wh, x, y, w, h;

        /* SETUP: create and open a small window in the work area */
        wh = wind_create(NAME | MOVER, wax + 8, way + 8, 120, 80);
        fw_chk_l(wh >= 0, "wind_create returned a handle", wh);
        if (wh >= 0) {
            wind_set_str(wh, WF_NAME, "ITEST");
            fw_chk_l(wind_open(wh, wax + 8, way + 8, 120, 80) != 0,
                     "wind_open succeeded", 0);
            wind_get(wh, WF_CURRXYWH, &x, &y, &w, &h);
            fw_chk(x == wax + 8 && y == way + 8 && w == 120 && h == 80,
                   "WF_CURRXYWH returns the opening geometry");
            wind_get(wh, WF_WORKXYWH, &x, &y, &w, &h);
            fw_chk(w < 120 && h < 80,
                   "window work area is smaller than the outer frame");
            /* TEARDOWN: close and delete the window, redraw desktop */
            fw_chk_l(wind_close(wh) != 0, "wind_close succeeded", 0);
            fw_chk_l(wind_delete(wh) != 0, "wind_delete succeeded", 0);
            form_dial(FMD_FINISH, 0, 0, 0, 0,
                      wax + 8, way + 8, 120, 80);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-070", "objc_draw() renders a filled G_BOX "
                "(verified pixel-exactly, then removed)")) {
        OBJECT tree[1];
        short px = (short)(wax + 16), py = (short)(way + 16);
        short below_before, below_after;

        /* SETUP: build a one-object tree: black solid box w/ border */
        tree[0].ob_next = -1;
        tree[0].ob_head = -1;
        tree[0].ob_tail = -1;
        tree[0].ob_type = G_BOX;
        tree[0].ob_flags = 0;
        tree[0].ob_state = 0;
        /* border colour 1, text 0, opaque, solid pattern 7, fill
         * colour 1, border thickness 1 */
        tree[0].ob_spec.index = 0x00011171L;
        tree[0].ob_x = px;
        tree[0].ob_y = py;
        tree[0].ob_width = 40;
        tree[0].ob_height = 20;

        wind_update(BEG_UPDATE);
        graf_mouse(M_OFF, NULL);
        below_before = pixel(px + 20, py + 25);   /* desktop background */
        objc_draw(tree, 0, 1, px, py, 40, 20);
        below_after = pixel(px + 20, py + 25);
        fw_chk_l(pixel(px + 20, py + 10) == 1,
                 "centre pixel has the fill colour",
                 pixel(px + 20, py + 10));
        fw_chk_l(below_after == below_before,
                 "pixel below the box untouched", below_after);
        graf_mouse(M_ON, NULL);
        wind_update(END_UPDATE);

        /* TEARDOWN: have the desktop repaint the dirtied area */
        form_dial(FMD_FINISH, 0, 0, 0, 0, px, py, 40, 20);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-080", "objc_offset() accumulates parent-relative "
                "positions")) {
        OBJECT tree[2];
        short ox = 0, oy = 0;

        /* parent box at (100,50) with one child at relative (7,9) */
        tree[0].ob_next = -1; tree[0].ob_head = 1; tree[0].ob_tail = 1;
        tree[0].ob_type = G_BOX; tree[0].ob_flags = 0;
        tree[0].ob_state = 0;
        tree[0].ob_spec.index = 0x00001100L;
        tree[0].ob_x = 100; tree[0].ob_y = 50;
        tree[0].ob_width = 50; tree[0].ob_height = 40;
        tree[1].ob_next = 0; tree[1].ob_head = -1; tree[1].ob_tail = -1;
        tree[1].ob_type = G_BOX; tree[1].ob_flags = 0x20; /* LASTOB */
        tree[1].ob_state = 0;
        tree[1].ob_spec.index = 0x00001100L;
        tree[1].ob_x = 7; tree[1].ob_y = 9;
        tree[1].ob_width = 10; tree[1].ob_height = 10;

        objc_offset(tree, 1, &ox, &oy);
        fw_chk_l(ox == 107, "child absolute x is 100+7", ox);
        fw_chk_l(oy == 59, "child absolute y is 50+9", oy);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-090", "form_center() centres an object on the "
                "screen")) {
        OBJECT tree[1];
        short cx = 0, cy = 0, cw = 0, ch = 0;

        tree[0].ob_next = -1; tree[0].ob_head = -1; tree[0].ob_tail = -1;
        tree[0].ob_type = G_BOX; tree[0].ob_flags = 0;
        tree[0].ob_state = 0;
        tree[0].ob_spec.index = 0x00001100L;
        tree[0].ob_x = 0; tree[0].ob_y = 0;
        tree[0].ob_width = 100; tree[0].ob_height = 60;

        form_center(tree, &cx, &cy, &cw, &ch);
        fw_chk_l(tree[0].ob_x == (scr_w - 100) / 2,
                 "object x centred horizontally", tree[0].ob_x);
        fw_chk(cw >= 100 && ch >= 60, "returned clip covers the object");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-100", "evnt_timer() waits approximately the "
                "requested time (500 ms, measured with the 200 Hz "
                "clock)")) {
        unsigned long t0 = hz200();
        unsigned long t1, dt;

        evnt_timer(500);                /* request 500 ms */
        t1 = hz200();
        dt = t1 - t0;                   /* in 5 ms ticks */
        fw_logf("  info: elapsed %lu ticks (%lu ms)", dt, dt * 5);
        fw_chk_l(dt >= 80, "at least ~400 ms elapsed", dt);
        fw_chk_l(dt <= 2000, "no more than ~10 s elapsed", dt);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-110", "graf_mouse() switches the mouse form and "
                "returns success (state restored)")) {
        fw_chk_l(graf_mouse(2, NULL) != 0, "busy bee form set", 0);
        /* TEARDOWN: back to the arrow */
        fw_chk_l(graf_mouse(ARROW, NULL) != 0, "arrow form restored", 0);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("aes-120", "shel_read() returns the command that "
                "started this application")) {
        static char cmd[128], tail[128];

        cmd[0] = tail[0] = '\0';
        if (fw_chk_l(shel_read(cmd, tail) != 0, "shel_read succeeded", 0))
            fw_logf("  info: started as '%s'", cmd);
        fw_end();
    }

    /* TEARDOWN (suite level): close the verification workstation and
     * deregister from the AES */
    v_clsvwk(vh);
    appl_exit();

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
