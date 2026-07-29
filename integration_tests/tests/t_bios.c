/*
 * t_bios.c - integration tests for the BIOS (trap #13)
 *
 * Tests the documented BIOS entry points that can be exercised
 * without user interaction and without destructive side effects:
 * console device status/output, Kbshift, Drvmap, Setexc, Tickcal,
 * Mediach, and the system/OS header consistency.
 *
 * Command line: '-l' lists the test cases without running them,
 * a case id as argument runs only that case (see fw_options()).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include "testfw.h"

/* trivial exception handler used by the Setexc test; never invoked */
static void dummy_handler(void)
{
}

/* read a system variable from supervisor mode */
static volatile unsigned long sv_value;
static long sv_addr;
static long read_sv_super(void)
{
    sv_value = *(volatile unsigned long *)sv_addr;
    return 0;
}
static unsigned long read_sysvar(long addr)
{
    sv_addr = addr;
    Supexec(read_sv_super);
    return sv_value;
}

int main(int argc, char *argv[])
{
    int fails;

    fw_options(argc, argv);
    fw_init("BIOS", "BIOS trap #13 functions", NULL);

    /* --------------------------------------------------------------- */
    if (fw_case("bios-010", "Bcostat(2) reports the console output device "
                "as ready")) {
        fw_chk_l(Bcostat(2) == -1, "Bcostat(2) == -1 (ready)", Bcostat(2));
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-020", "Bconout(2,c) prints a character on the "
                "console and Bconstat(2) returns a defined value")) {
        long st;
        Bconout(2, '*');                /* visible on screen */
        Bconout(2, 13);
        Bconout(2, 10);
        fw_chk(1, "Bconout(2) returned (no hang/crash)");
        st = Bconstat(2);
        fw_chk_l(st == 0 || st == -1, "Bconstat(2) is 0 or -1", st);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-030", "Kbshift(-1) reads the shift key state "
                "without changing it")) {
        long k1 = Kbshift(-1);
        long k2 = Kbshift(-1);
        fw_chk_l((k1 & ~0xffL) == 0, "state fits in the documented 8 bits",
                 k1);
        fw_chk_l(k1 == k2, "state is stable across two reads", k2);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-040", "Kbshift(mode) sets a new shift state and "
                "returns the old one (state restored afterwards)")) {
        /* SETUP: remember the current shift state */
        long orig = Kbshift(-1);
        long old = Kbshift(0x01);       /* set right-shift only */
        fw_chk_l(old == orig, "Kbshift(set) returned the previous state",
                 old);
        fw_chk_l(Kbshift(-1) == 0x01, "new state readable", Kbshift(-1));
        /* TEARDOWN: restore the original shift state */
        Kbshift((short)orig);
        fw_chk_l(Kbshift(-1) == orig, "original state restored",
                 Kbshift(-1));
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-050", "Drvmap() reports at least one connected "
                "drive, including the current GEMDOS drive")) {
        long map = Drvmap();
        int cur = (int)Dgetdrv();
        fw_chk_l(map != 0, "drive map is not empty", map);
        fw_logf("  info: Drvmap=0x%08lx, current drive=%c:", map, 'A' + cur);
        fw_chk_l((map & (1L << cur)) != 0,
                 "bit for the current drive is set", map);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-060", "Setexc() reads a vector, installs a new "
                "handler and restores the original (trap #15, vector "
                "0x2F, which TOS leaves unused)")) {
        /* SETUP: read the current trap #15 vector without changing it */
        long orig = (long)Setexc(0x2f, (void (*)(void))-1L);
        long back;
        fw_chk(1, "Setexc inquire returned");
        /* install our dummy handler */
        (void)Setexc(0x2f, dummy_handler);
        back = (long)Setexc(0x2f, (void (*)(void))-1L);
        fw_chk_l(back == (long)dummy_handler,
                 "vector reads back as the installed handler", back);
        /* TEARDOWN: restore the original vector */
        (void)Setexc(0x2f, (void (*)(void))orig);
        back = (long)Setexc(0x2f, (void (*)(void))-1L);
        fw_chk_l(back == orig, "original vector restored", back);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-070", "Tickcal() returns the documented 20 ms "
                "system timer calibration")) {
        fw_chk_l(Tickcal() == 20, "Tickcal() == 20", Tickcal());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-080", "Getbpb/Mediach: media change status of "
                "floppy drive A is a defined value")) {
        if (Drvmap() & 1) {
            /* only Mediach is used: unlike Getbpb it has no side
             * effects */
            long mc = Mediach(0);
            fw_chk_l(mc >= 0 && mc <= 2,
                     "Mediach(0) in the documented 0..2 range", mc);
            fw_end();
        } else {
            fw_skipf("no floppy drive A: connected on this machine");
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-090", "the 200 Hz system tick advances (_hz_200 "
                "system variable increments over a Vsync wait)")) {
        unsigned long t1 = read_sysvar(0x4baL);
        unsigned long t2;
        Vsync();
        Vsync();
        t2 = read_sysvar(0x4baL);
        fw_chk_l(t2 > t1, "_hz_200 increased across two Vsync()s",
                 (long)(t2 - t1));
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("bios-100", "OS header is consistent (version, sysbase)")) {
        unsigned long sysbase = read_sysvar(0x4f2L);
        fw_chk_l(sysbase != 0 && (sysbase & 1) == 0,
                 "_sysbase is a valid even address", (long)sysbase);
        fw_chk_l(fw_si.tos_version >= 0x0100,
                 "TOS version is at least 1.00", (long)fw_si.tos_version);
        fw_logf("  info: TOS 0x%04x, %s", fw_si.tos_version,
                fw_si.is_emutos ? "EmuTOS" : "Atari TOS or other");
        fw_end();
    }

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
