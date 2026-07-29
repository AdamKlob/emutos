/*
 * t_vdi.c - integration tests for the VDI (trap #2, GSX/GEM VDI)
 *
 * Opens a virtual screen workstation on top of the AES physical
 * workstation and tests: workstation open values, text output with
 * BOTH the 8 pixel and the 16 pixel font height (vst_height), text
 * extent calculation, polylines, filled bars, write modes, clipping
 * and raster copies (vro_cpyfm), all verified pixel-exactly with
 * v_get_pixel.
 *
 * The screen is locked with wind_update() while drawing and the
 * desktop is asked to redraw itself at the end (form_dial FMD_FINISH),
 * so no garbage remains (teardown).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <gem.h>
#include <stdio.h>
#include <string.h>
#include "testfw.h"

static short vh;                        /* VDI workstation handle */
static short scr_w, scr_h;              /* screen size from v_opnvwk */
static short dx, dy;                    /* origin of our drawing area */

/* pixel colour index at (x,y), relative to the drawing area origin */
static short pix(int x, int y)
{
    short pel, idx;

    v_get_pixel(vh, (short)(dx + x), (short)(dy + y), &pel, &idx);
    return idx;
}

/* true if any pixel in the given area (relative to the drawing area)
 * has a non-background colour index */
static int area_has_ink(int x, int y, int w, int h)
{
    int i, j;

    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if (pix(x + i, y + j) != 0)
                return 1;
    return 0;
}

/* draw a filled bar in the current fill style */
static void bar(int x1, int y1, int x2, int y2)
{
    short pxy[4];

    pxy[0] = (short)(dx + x1); pxy[1] = (short)(dy + y1);
    pxy[2] = (short)(dx + x2); pxy[3] = (short)(dy + y2);
    v_bar(vh, pxy);
}

/* erase (draw in background colour 0) a rectangle of the drawing area */
static void erase(int x1, int y1, int x2, int y2)
{
    vsf_color(vh, 0);
    vsf_interior(vh, 1);                /* solid */
    vswr_mode(vh, MD_REPLACE);
    bar(x1, y1, x2, y2);
}

/* Select a system font by its CELL height.  The height passed to
 * vst_height() is the distance from baseline to top, NOT the cell
 * height (see vdi_vst_height in the EmuTOS VDI), so we probe request
 * values until the returned cell height matches.  Returns the cell
 * width, or 0 if no font with that cell height exists. */
static short select_cell_height(int target)
{
    short cw, ch, cellw, cellh;
    short req;

    for (req = 1; req <= 32; req++) {
        vst_height(vh, req, &cw, &ch, &cellw, &cellh);
        if (cellh == target)
            return cellw;
    }
    return 0;
}

/* run the text rendering checks for one requested cell height */
static void text_height_case(const char *id, int height)
{
    char desc[96];
    short cw, ch, cellw, cellh;
    short extent[8];

    snprintf(desc, sizeof(desc), "text output with the %d pixel font "
             "(vst_height, vqt_extent, v_gtext, pixel verification)",
             height);
    if (!fw_case(id, desc))
        return;

    /* SETUP: select the font with the requested cell height */
    cellw = select_cell_height(height);
    if (cellw == 0) {
        fw_skipf("no system font with a %d pixel cell height is "
                 "available on this workstation", height);
        return;
    }
    cellh = (short)height;
    fw_chk_l(cellw > 0, "cell width positive", cellw);

    vqt_extent(vh, "MM", extent);
    fw_chk_l(extent[2] - extent[0] == 2 * cellw,
             "vqt_extent width of 'MM' equals 2 cells",
             extent[2] - extent[0]);
    fw_chk_l(extent[5] - extent[1] == cellh || extent[7] - extent[1] == cellh,
             "vqt_extent height equals the cell height",
             extent[5] - extent[1]);

    /* draw text and verify that ink appeared in the cell area */
    erase(0, 0, 8 * cellw, 2 * cellh + 2);
    vst_alignment(vh, 0, 5, &cw, &ch);  /* left, top */
    vst_color(vh, 1);
    v_gtext(vh, (short)(dx + 0), (short)(dy + 0), "Ag");
    fw_chk(area_has_ink(0, 0, 2 * cellw, cellh),
           "glyph pixels rendered inside the two character cells");
    fw_chk(!area_has_ink(2 * cellw + 1, 0, cellw, cellh),
           "no pixels rendered beyond the text");

    /* TEARDOWN: erase the text, restore baseline alignment */
    erase(0, 0, 8 * cellw, 2 * cellh + 2);
    vst_alignment(vh, 0, 0, &cw, &ch);
    fw_end();
}

int main(int argc, char *argv[])
{
    short work_in[11], work_out[57];
    short i, junk;
    short wx, wy, ww, whh;
    int fails;

    fw_options(argc, argv);
    fw_init("VDI", "VDI graphics (workstation, text 8px/16px, lines, "
            "fills, clipping, raster ops)", NULL);

    /* the VDI screen driver is reached through the AES workstation */
    if (appl_init() < 0) {
        if (fw_case("vdi-000", "AES/VDI environment is available"))
            fw_skipf("appl_init() failed: no AES running (started from "
                     "AUTO folder?), VDI screen tests are not applicable");
        fails = fw_done();
        Pterm(fails);
    }

    /* SETUP (suite level): open the virtual screen workstation used by
     * all cases (also needed when a single case is selected) */
    {
        short junk2;
        vh = graf_handle(&junk, &junk2, &junk, &junk2);
    }
    for (i = 0; i < 10; i++)
        work_in[i] = 1;
    work_in[0] = (short)(Getrez() + 2);
    work_in[10] = 2;                    /* raster coordinates */
    v_opnvwk(work_in, &vh, work_out);
    if (vh <= 0) {
        if (fw_case("vdi-000", "a virtual screen workstation can be "
                    "opened")) {
            fw_failf("v_opnvwk() failed (handle %d)", vh);
            fw_end();
        }
        appl_exit();
        fails = fw_done();
        Pterm(fails);
    }
    scr_w = (short)(work_out[0] + 1);
    scr_h = (short)(work_out[1] + 1);

    /* --------------------------------------------------------------- */
    if (fw_case("vdi-010", "v_opnvwk() opens a virtual screen "
                "workstation with plausible metrics")) {
        fw_chk_l(vh > 0, "workstation handle is positive", vh);
        fw_chk_l(scr_w >= 320, "screen width plausible", scr_w);
        fw_chk_l(scr_h >= 200, "screen height plausible", scr_h);
        fw_chk_l(work_out[13] >= 2, "at least 2 colours", work_out[13]);
        if (fw_si.has_linea) {
            fw_chk_l(scr_w == LA_UW(LA_V_REZ_HZ),
                     "width matches Line-A V_REZ_HZ", scr_w);
            fw_chk_l(scr_h == LA_UW(LA_V_REZ_VT),
                     "height matches Line-A V_REZ_VT", scr_h);
        }
        fw_end();
    }

    /* SETUP for all drawing cases: lock the screen against AES
     * redraws and pick a 120 pixel high drawing area at the bottom
     * left of the screen (fits even a 320x200 mode) */
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    dx = 16;
    dy = (short)(scr_h - 120);
    erase(0, 0, scr_w / 2, 118);

    /* --------------------------------------------------------------- */
    text_height_case("vdi-020", 8);
    text_height_case("vdi-030", 16);

    /* --------------------------------------------------------------- */
    if (fw_case("vdi-040", "v_pline() draws a straight line exactly "
                "between its endpoints")) {
        short pxy[4];
        int x, ok = 1;

        vsl_color(vh, 1);
        vswr_mode(vh, MD_REPLACE);
        pxy[0] = (short)(dx + 10); pxy[1] = (short)(dy + 40);
        pxy[2] = (short)(dx + 70); pxy[3] = (short)(dy + 40);
        v_pline(vh, 2, pxy);
        for (x = 10; x <= 70; x++)
            if (pix(x, 40) != 1)
                ok = 0;
        fw_chk(ok, "every pixel between the endpoints is set");
        fw_chk_l(pix(9, 40) == 0, "pixel before the start is untouched",
                 pix(9, 40));
        fw_chk_l(pix(71, 40) == 0, "pixel after the end is untouched",
                 pix(71, 40));
        /* TEARDOWN: erase the line */
        erase(0, 35, 80, 45);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vdi-050", "v_bar() fills a rectangle; XOR write mode "
                "inverts it back to the background")) {
        vsf_color(vh, 1);
        vsf_interior(vh, 1);            /* solid fill */
        vsf_perimeter(vh, 0);
        vswr_mode(vh, MD_REPLACE);
        bar(10, 50, 40, 70);
        fw_chk_l(pix(25, 60) == 1, "centre of the bar filled",
                 pix(25, 60));
        fw_chk_l(pix(10, 50) == 1, "top-left corner filled", pix(10, 50));
        fw_chk_l(pix(41, 60) == 0, "outside right edge untouched",
                 pix(41, 60));

        /* drawing the same bar in XOR mode must erase it completely */
        vswr_mode(vh, MD_XOR);
        bar(10, 50, 40, 70);
        fw_chk(!area_has_ink(10, 50, 31, 21), "XOR redraw erased the bar");
        /* TEARDOWN: restore replace mode (area already blank) */
        vswr_mode(vh, MD_REPLACE);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vdi-060", "vs_clip() prevents drawing outside the "
                "clipping rectangle")) {
        short clip[4];

        /* SETUP: clip to a small window inside the drawing area */
        clip[0] = (short)(dx + 0);  clip[1] = (short)(dy + 80);
        clip[2] = (short)(dx + 20); clip[3] = (short)(dy + 90);
        vs_clip(vh, 1, clip);

        vsf_color(vh, 1);
        vswr_mode(vh, MD_REPLACE);
        bar(0, 80, 60, 90);             /* wider than the clip window */
        fw_chk_l(pix(10, 85) == 1, "pixel inside the clip window drawn",
                 pix(10, 85));
        fw_chk_l(pix(30, 85) == 0, "pixel outside the clip window NOT "
                 "drawn", pix(30, 85));

        /* TEARDOWN: disable clipping and erase */
        vs_clip(vh, 0, clip);
        erase(0, 78, 70, 92);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vdi-070", "vro_cpyfm() round-trips a screen block "
                "through a memory raster and back")) {
        MFDB scr, mem;
        short pxy[8];
        short planes;
        long formsize;

        /* SETUP: draw a small marker bar to copy around */
        vsf_color(vh, 1);
        vswr_mode(vh, MD_REPLACE);
        bar(10, 100, 25, 110);

        memset(&scr, 0, sizeof(scr));   /* fd_addr NULL = the screen */

        planes = fw_si.has_linea ? (short)LA_UW(LA_VPLANES) : 8;
        formsize = 2L * 2 * 16 * planes;   /* 32x16 raster, word aligned */
        memset(&mem, 0, sizeof(mem));
        mem.fd_addr = (void *)Malloc(formsize);
        mem.fd_w = 32;
        mem.fd_h = 16;
        mem.fd_wdwidth = 2;
        mem.fd_stand = 0;
        mem.fd_nplanes = planes;

        if (fw_chk(mem.fd_addr != NULL, "raster buffer allocated")) {
            /* copy screen block (marker) into the memory raster */
            pxy[0] = (short)(dx + 8);  pxy[1] = (short)(dy + 98);
            pxy[2] = (short)(dx + 39); pxy[3] = (short)(dy + 113);
            pxy[4] = 0; pxy[5] = 0; pxy[6] = 31; pxy[7] = 15;
            vro_cpyfm(vh, S_ONLY, pxy, &scr, &mem);

            /* erase the marker on screen */
            erase(8, 98, 39, 113);
            fw_chk(!area_has_ink(8, 98, 32, 16),
                   "marker erased on screen");

            /* copy the saved block back to a different position */
            pxy[0] = 0; pxy[1] = 0; pxy[2] = 31; pxy[3] = 15;
            pxy[4] = (short)(dx + 58);  pxy[5] = (short)(dy + 98);
            pxy[6] = (short)(dx + 89); pxy[7] = (short)(dy + 113);
            vro_cpyfm(vh, S_ONLY, pxy, &mem, &scr);
            fw_chk_l(pix(60, 102) == 1,
                     "marker pixels reappeared at the new position",
                     pix(60, 102));

            /* TEARDOWN: erase everything and free the raster buffer */
            erase(8, 98, 95, 115);
            Mfree(mem.fd_addr);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("vdi-080", "vq_extnd() returns extended workstation "
                "information consistent with v_opnvwk()")) {
        short ext[57];

        vq_extnd(vh, 0, ext);
        fw_chk_l(ext[0] == work_out[0], "screen width consistent",
                 ext[0]);
        fw_chk_l(ext[1] == work_out[1], "screen height consistent",
                 ext[1]);
        vq_extnd(vh, 1, ext);
        fw_chk_l(ext[4] >= 1, "number of planes reported", ext[4]);
        if (fw_si.has_linea)
            fw_chk_l(ext[4] == LA_UW(LA_VPLANES),
                     "planes match Line-A v_planes", ext[4]);
        fw_end();
    }

    /* TEARDOWN for the whole suite: erase our drawing area, unlock the
     * screen, make the AES redraw the desktop, close the workstation */
    erase(0, 0, scr_w / 2, 118);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
    wind_get(0, WF_WORKXYWH, &wx, &wy, &ww, &whh);
    form_dial(FMD_FINISH, 0, 0, 0, 0, 0, 0, scr_w, scr_h);
    v_clsvwk(vh);
    appl_exit();

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
