/*
 * bootchk.c - minimal boot verification program (BOOTCHK.PRG)
 *
 * This program is placed in the AUTO folder of a bootable hard disk
 * image.  When EmuTOS has successfully booted from that image, the
 * AUTO folder is executed and this program can run: it verifies that
 * the system booted from the hard disk and that the boot partition's
 * filesystem is readable and writable, writes the detailed report to
 * TESTLOG.TXT and the machine-readable marker to TESTDONE.TXT on the
 * boot drive, and finally powers the emulator off through NatFeats
 * (Hatari), so the host script can collect the results from the
 * image.
 *
 * Used by the Hatari-only boot test scenarios of run_tests.sh; it can
 * also be placed in the AUTO folder of a real hard disk.
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <stdio.h>
#include <string.h>
#include "testfw.h"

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
    long r;

    fw_options(argc, argv);
    fw_init("BOOT", "hard disk boot verification (runs from the AUTO "
            "folder of the boot device)", NULL);

    /* --------------------------------------------------------------- */
    if (fw_case("boot-010", "EmuTOS booted from a hard disk partition "
                "(boot device is C: or later)")) {
        unsigned int bootdev =
            (unsigned int)(read_sysvar(0x446L) >> 16);  /* _bootdev */
        int curdrv = (int)Dgetdrv();
        fw_logf("  info: _bootdev=%u, current drive=%c:",
                bootdev, 'A' + curdrv);
        fw_chk_l(bootdev >= 2, "_bootdev is a hard disk drive", bootdev);
        fw_chk_l(curdrv >= 2, "AUTO folder runs from a hard disk drive",
                 curdrv);
        fw_chk_l((Drvmap() & (1L << curdrv)) != 0,
                 "boot drive present in the BIOS drive map", Drvmap());
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("boot-020", "the boot partition's filesystem is "
                "readable (directory of the boot drive lists the AUTO "
                "folder)")) {
        _DTA dta, *olddta;
        int found_auto = 0;

        /* SETUP: preserve the caller's DTA */
        olddta = Fgetdta();
        Fsetdta(&dta);
        r = Fsfirst("\\*.*", 0x37);     /* everything incl. folders */
        while (r == 0) {
            if (strcmp(dta.dta_name, "AUTO") == 0)
                found_auto = 1;
            r = Fsnext();
        }
        /* TEARDOWN: restore the caller's DTA */
        Fsetdta(olddta);
        fw_chk(found_auto, "AUTO folder found in the root directory");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("boot-030", "the boot partition is writable (a file "
                "can be created, read back and deleted)")) {
        long h = Fcreate("\\BOOTWR.TMP", 0);
        fw_chk_l(h >= 0, "Fcreate on the boot drive succeeded", h);
        if (h >= 0) {
            char buf[16];
            Fwrite((short)h, 8, "BOOTTEST");
            Fclose((short)h);
            h = Fopen("\\BOOTWR.TMP", 0);
            fw_chk_l(h >= 0, "file reopens", h);
            if (h >= 0) {
                memset(buf, 0, sizeof(buf));
                Fread((short)h, 8, buf);
                fw_chk(memcmp(buf, "BOOTTEST", 8) == 0,
                       "data read back intact");
                Fclose((short)h);
            }
            /* TEARDOWN: remove the temporary file */
            r = Fdelete("\\BOOTWR.TMP");
            fw_chk_l(r == 0, "temporary file deleted", r);
        }
        fw_end();
    }

    fails = fw_done();

    /* write the machine-readable completion marker for the host */
    {
        long h = Fcreate("\\TESTDONE.TXT", 0);
        if (h >= 0) {
            char buf[64];
            snprintf(buf, sizeof(buf), "FAILED=%d\r\nLAUNCH_ERRORS=0\r\n",
                     fails);
            Fwrite((short)h, strlen(buf), buf);
            Fclose((short)h);
        }
    }

    /* under an emulator with NatFeats: power off if requested by the
     * host script (flag file present) */
    {
        long h = Fopen("\\SHUTDOWN.FLG", 0);
        if (h >= 0) {
            Fclose((short)h);
            fw_nf_shutdown();
        }
    }

    Pterm(fails);
    return fails;                       /* not reached */
}
