/*
 * t_gemdos.c - integration tests for GEMDOS (trap #1)
 *
 * Tests file management (create/write/read/seek/rename/attributes/
 * delete), directory management (Dcreate/Dsetpath/Dgetpath/Ddelete),
 * directory searching (Fsfirst/Fsnext), memory management (Malloc/
 * Mfree/Mshrink/Mxalloc including TT-RAM), drive functions and the
 * system clock.
 *
 * Storage discipline: everything is created below a temporary
 * directory ITSTTMP in the current directory; every test case removes
 * the files it created (teardown), and a final case verifies that
 * nothing was left behind.  Peak temporary storage use is about 1 MB,
 * far below the 1 GB budget.  The log file (TESTLOG.TXT) is the only
 * file that intentionally remains.
 *
 * Command line: '-l' lists the test cases without running them,
 * a case id as argument runs only that case (see fw_options()).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <string.h>
#include "testfw.h"

#define TMPDIR   "ITSTTMP"
#define BUFSIZE  16384L             /* I/O buffer (Malloc'd) */
#define BIGSIZE  (1024L * 1024L)    /* "large file" test size: 1 MB */

#define ALTRAM_BASE 0x01000000UL    /* alternate RAM starts above 16MB */

/* Mxalloc allocation modes MX_STRAM (0, ST-RAM only) and MX_TTRAM
 * (1, alternate RAM only) come from <mint/ostruct.h> */

static char *iobuf;                 /* BUFSIZE bytes */

static void fill_pattern(char *buf, long len, unsigned long seed)
{
    long i;
    for (i = 0; i < len; i++) {
        seed = seed * 1103515245UL + 12345UL;
        buf[i] = (char)(seed >> 16);
    }
}

static int check_pattern(const char *buf, long len, unsigned long seed)
{
    long i;
    for (i = 0; i < len; i++) {
        seed = seed * 1103515245UL + 12345UL;
        if (buf[i] != (char)(seed >> 16))
            return 0;
    }
    return 1;
}

int main(int argc, char *argv[])
{
    char path[130];
    long r;
    int fails;

    fw_options(argc, argv);
    fw_init("GEMDOS", "GEMDOS trap #1 functions "
            "(files, directories, memory, drives, clock)", NULL);

    /* --------------------------------------------------------------- */
    if (fw_case("dos-010", "Sversion() returns the GEMDOS version")) {
        unsigned int v = (unsigned int)Sversion();
        fw_logf("  info: Sversion=0x%04x", v);
        fw_chk(v != 0, "version word is not zero");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-020", "Dgetdrv()/Dsetdrv() report and select the "
                "current drive")) {
        int drv = (int)Dgetdrv();
        long map = Dsetdrv(drv);        /* re-select the same drive */
        fw_chk_l(drv >= 0 && drv <= 25, "current drive in A..Z", drv);
        fw_chk_l((map & (1L << drv)) != 0,
                 "Dsetdrv map contains the current drive", map);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-030", "Dfree() reports plausible free space "
                "figures")) {
        long info[4];                   /* free, total, secsize, clsize */
        r = Dfree(info, 0);             /* current drive */
        fw_chk_l(r == 0, "Dfree succeeded", r);
        if (r == 0) {
            fw_logf("  info: free=%ld clusters, total=%ld, secsize=%ld, "
                    "clustsize=%ld", info[0], info[1], info[2], info[3]);
            fw_chk_l(info[2] > 0, "sector size positive", info[2]);
            fw_chk_l(info[3] > 0, "cluster size positive", info[3]);
            fw_chk_l(info[0] <= info[1], "free <= total", info[0]);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-040", "Malloc()/Mfree() allocate and release "
                "memory; the allocation is usable")) {
        long avail = (long)Malloc(-1L);
        char *p;
        fw_chk_l(avail > 0, "Malloc(-1) reports free memory", avail);
        p = (char *)Malloc(BUFSIZE);
        fw_chk(p != NULL, "Malloc(16 KB) succeeded");
        if (p) {
            /* write both ends to prove the block is usable */
            p[0] = 0x55; p[BUFSIZE - 1] = (char)0xaa;
            fw_chk(p[0] == 0x55 && p[BUFSIZE - 1] == (char)0xaa,
                   "allocated block is writable");
            /* TEARDOWN: release the block */
            r = Mfree(p);
            fw_chk_l(r == 0, "Mfree succeeded", r);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-050", "Mshrink() shrinks a Malloc'd block in "
                "place")) {
        char *p = (char *)Malloc(BUFSIZE);
        fw_chk(p != NULL, "Malloc(16 KB) succeeded");
        if (p) {
            r = Mshrink(p, 1024L);
            fw_chk_l(r == 0, "Mshrink to 1 KB succeeded", r);
            p[1023] = 1;                /* still usable */
            /* TEARDOWN: release the block */
            fw_chk_l(Mfree(p) == 0, "Mfree succeeded", 0);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-052", "Mxalloc() allocates ST-RAM when mode 0 "
                "(ST-RAM only) is requested")) {
        long maxst = (long)Mxalloc(-1L, MX_STRAM);
        if (maxst == -32) {             /* EINVFN: GEMDOS < 0.19 */
            fw_skipf("this GEMDOS does not implement Mxalloc "
                     "(TOS < 2.0)");
        } else {
            char *p;
            fw_chk_l(maxst > 0, "Mxalloc(-1,0) reports free ST-RAM",
                     maxst);
            p = (char *)Mxalloc(BUFSIZE, MX_STRAM);
            fw_chk(p != NULL, "Mxalloc(16 KB, ST-RAM) succeeded");
            if (p) {
                fw_chk_l((unsigned long)p < fw_si.stram,
                         "block address lies inside ST-RAM", (long)p);
                p[0] = 0x55; p[BUFSIZE - 1] = (char)0xaa;
                fw_chk(p[0] == 0x55 && p[BUFSIZE - 1] == (char)0xaa,
                       "allocated block is writable");
                /* TEARDOWN: release the block */
                fw_chk_l(Mfree(p) == 0, "Mfree succeeded", 0);
            }
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-054", "Mxalloc() allocates alternate RAM (TT-RAM) "
                "when mode 1 (TT-RAM only) is requested; skipped when "
                "the machine has no TT-RAM")) {
        if (fw_si.ttram == 0) {
            fw_skipf("no TT-RAM installed on this machine (ramvalid/"
                     "ramtop report none)");
        } else if ((long)Mxalloc(-1L, MX_TTRAM) == -32) {
            fw_skipf("this GEMDOS does not implement Mxalloc "
                     "(TOS < 2.0)");
        } else {
            long maxtt = (long)Mxalloc(-1L, MX_TTRAM);
            char *p;
            fw_logf("  info: TT-RAM installed: %lu bytes, largest free "
                    "block %ld bytes", fw_si.ttram, maxtt);
            fw_chk_l(maxtt > 0, "Mxalloc(-1,1) reports free TT-RAM",
                     maxtt);
            p = (char *)Mxalloc(BUFSIZE, MX_TTRAM);
            fw_chk(p != NULL, "Mxalloc(16 KB, TT-RAM) succeeded");
            if (p) {
                fw_chk_l((unsigned long)p >= ALTRAM_BASE,
                         "block address lies in alternate RAM "
                         "(above 16 MB)", (long)p);
                /* write both ends to prove the block is usable */
                p[0] = 0x55; p[BUFSIZE - 1] = (char)0xaa;
                fw_chk(p[0] == 0x55 && p[BUFSIZE - 1] == (char)0xaa,
                       "allocated TT-RAM block is writable");
                /* TEARDOWN: release the block */
                fw_chk_l(Mfree(p) == 0, "Mfree succeeded", 0);
            }
            fw_end();
        }
    }

    /* allocate the shared I/O buffer for the file tests */
    iobuf = (char *)Malloc(BUFSIZE);
    if (!iobuf) {
        if (fw_case("dos-060", "I/O buffer allocation for the file "
                    "tests")) {
            fw_failf("Malloc(%ld) failed, cannot run the file tests",
                     BUFSIZE);
            fw_end();
        }
        fails = fw_done();
        Pterm(fails);
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-060", "Dcreate/Dsetpath/Dgetpath/Ddelete manage a "
                "directory")) {
        /* SETUP: create the temporary test directory */
        r = Dcreate(TMPDIR);
        fw_chk_l(r == 0, "Dcreate(" TMPDIR ") succeeded", r);
        r = Dsetpath(TMPDIR);
        fw_chk_l(r == 0, "Dsetpath into it succeeded", r);
        r = Dgetpath(path, 0);
        fw_chk_l(r == 0, "Dgetpath succeeded", r);
        fw_logf("  info: current path now '%s'", path);
        fw_chk(strstr(path, TMPDIR) != NULL,
               "current path contains the new directory name");
        /* TEARDOWN: leave and delete the directory again */
        r = Dsetpath("..");
        fw_chk_l(r == 0, "Dsetpath('..') succeeded", r);
        r = Ddelete(TMPDIR);
        fw_chk_l(r == 0, "Ddelete succeeded", r);
        fw_end();
    }

    /* SETUP for all following file cases: (re)create the temporary
     * directory; it is removed again by the suite-level teardown at
     * the end (and verified empty by case dos-150) */
    (void)Dcreate(TMPDIR);

    /* --------------------------------------------------------------- */
    if (fw_case("dos-070", "Fcreate/Fwrite/Fclose then Fopen/Fread "
                "round-trip a 16 KB pattern file")) {
        long h = Fcreate(TMPDIR "\\RW.DAT", 0);
        fw_chk_l(h >= 0, "Fcreate succeeded", h);
        if (h >= 0) {
            fill_pattern(iobuf, BUFSIZE, 42);
            r = Fwrite((short)h, BUFSIZE, iobuf);
            fw_chk_l(r == BUFSIZE, "Fwrite wrote all bytes", r);
            fw_chk_l(Fclose((short)h) == 0, "Fclose succeeded", 0);
            memset(iobuf, 0, BUFSIZE);
            h = Fopen(TMPDIR "\\RW.DAT", 0);
            fw_chk_l(h >= 0, "Fopen for reading succeeded", h);
            if (h >= 0) {
                r = Fread((short)h, BUFSIZE, iobuf);
                fw_chk_l(r == BUFSIZE, "Fread read all bytes", r);
                fw_chk(check_pattern(iobuf, BUFSIZE, 42),
                       "data read back matches the written pattern");
                Fclose((short)h);
            }
        }
        /* TEARDOWN: remove the test file */
        r = Fdelete(TMPDIR "\\RW.DAT");
        fw_chk_l(r == 0, "Fdelete succeeded", r);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-080", "Fseek() positions correctly from start, "
                "current position and end of file")) {
        long h = Fcreate(TMPDIR "\\SEEK.DAT", 0);
        fw_chk_l(h >= 0, "Fcreate succeeded", h);
        if (h >= 0) {
            fill_pattern(iobuf, 1000, 7);
            Fwrite((short)h, 1000, iobuf);
            r = Fseek(100, (short)h, 0);        /* SEEK_SET */
            fw_chk_l(r == 100, "seek to absolute 100", r);
            r = Fseek(50, (short)h, 1);         /* SEEK_CUR */
            fw_chk_l(r == 150, "relative seek to 150", r);
            r = Fseek(-100, (short)h, 2);       /* SEEK_END */
            fw_chk_l(r == 900, "seek to end-100 = 900", r);
            {
                char c;
                Fread((short)h, 1, &c);
                fill_pattern(iobuf, 1000, 7);
                fw_chk(c == iobuf[900],
                       "byte read at position 900 matches");
            }
            Fclose((short)h);
        }
        /* TEARDOWN: remove the test file */
        Fdelete(TMPDIR "\\SEEK.DAT");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-090", "Frename() renames a file; the old name "
                "disappears, the new one is openable")) {
        long h = Fcreate(TMPDIR "\\OLD.DAT", 0);
        if (h >= 0) {
            Fwrite((short)h, 4, "test");
            Fclose((short)h);
        }
        r = Frename(0, TMPDIR "\\OLD.DAT", TMPDIR "\\NEW.DAT");
        fw_chk_l(r == 0, "Frename succeeded", r);
        h = Fopen(TMPDIR "\\OLD.DAT", 0);
        fw_chk_l(h < 0, "old name no longer opens", h);
        if (h >= 0) Fclose((short)h);
        h = Fopen(TMPDIR "\\NEW.DAT", 0);
        fw_chk_l(h >= 0, "new name opens", h);
        if (h >= 0) Fclose((short)h);
        /* TEARDOWN: remove the test file (under either name) */
        Fdelete(TMPDIR "\\NEW.DAT");
        Fdelete(TMPDIR "\\OLD.DAT");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-100", "Fattrib() sets and clears the read-only "
                "attribute")) {
        long h = Fcreate(TMPDIR "\\ATTR.DAT", 0);
        if (h >= 0) Fclose((short)h);
        r = Fattrib(TMPDIR "\\ATTR.DAT", 1, 0x01);      /* set read-only */
        fw_chk_l(r >= 0, "setting the read-only attribute succeeded", r);
        r = Fattrib(TMPDIR "\\ATTR.DAT", 0, 0);         /* inquire */
        fw_chk_l((r & 0x01) == 0x01, "read-only attribute reads back", r);
        /* TEARDOWN: clear the attribute again and delete the file */
        r = Fattrib(TMPDIR "\\ATTR.DAT", 1, 0x00);
        fw_chk_l(r >= 0, "clearing the attribute succeeded", r);
        r = Fdelete(TMPDIR "\\ATTR.DAT");
        fw_chk_l(r == 0, "file deletable after clearing read-only", r);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-110", "Fdatime() reads a plausible file time "
                "stamp")) {
        long h = Fcreate(TMPDIR "\\TIME.DAT", 0);
        fw_chk_l(h >= 0, "Fcreate succeeded", h);
        if (h >= 0) {
            unsigned short dt[2];                /* time, date */
            Fdatime((void *)dt, (short)h, 0);    /* read time stamp */
            fw_logf("  info: raw time=0x%04x date=0x%04x", dt[0], dt[1]);
            fw_chk(((dt[1] >> 5) & 0x0f) >= 1
                   && ((dt[1] >> 5) & 0x0f) <= 12, "month in 1..12");
            fw_chk((dt[1] & 0x1f) >= 1 && (dt[1] & 0x1f) <= 31,
                   "day in 1..31");
            fw_chk((dt[0] >> 11) <= 23, "hour in 0..23");
            Fclose((short)h);
        }
        /* TEARDOWN: remove the test file */
        Fdelete(TMPDIR "\\TIME.DAT");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-120", "Fsfirst/Fsnext enumerate exactly the files "
                "created in the test directory")) {
        _DTA dta, *olddta;
        int found = 0, i;
        long h;

        /* SETUP: create three files and save the caller's DTA */
        for (i = 0; i < 3; i++) {
            char name[40];
            strcpy(name, TMPDIR "\\FND0.DAT");
            name[sizeof(TMPDIR) + 3] = (char)('0' + i);
            h = Fcreate(name, 0);
            if (h >= 0) Fclose((short)h);
        }
        olddta = Fgetdta();
        Fsetdta(&dta);

        r = Fsfirst(TMPDIR "\\FND?.DAT", 0);
        while (r == 0) {
            found++;
            fw_logf("  info: found '%s' size=%ld", dta.dta_name,
                    dta.dta_size);
            r = Fsnext();
        }
        fw_chk_l(found == 3, "exactly 3 matching files found", found);

        /* TEARDOWN: restore the DTA and delete the files */
        Fsetdta(olddta);
        for (i = 0; i < 3; i++) {
            char name[40];
            strcpy(name, TMPDIR "\\FND0.DAT");
            name[sizeof(TMPDIR) + 3] = (char)('0' + i);
            Fdelete(name);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-130", "a 1 MB file can be written in chunks, read "
                "back and verified (exercises FAT cluster chains)")) {
        long info[4];
        long freebytes;

        Dfree(info, 0);
        freebytes = info[0] * info[2] * info[3];
        if ((unsigned long)freebytes < 4UL * BIGSIZE
            && freebytes >= 0 && info[0] != 0x7fffffffL) {
            fw_skipf("not enough free storage (%ld bytes) for a safe "
                     "1 MB file test", freebytes);
        } else {
            long h = Fcreate(TMPDIR "\\BIG.DAT", 0);
            long total = 0, chunk;
            unsigned long seed = 4711;
            fw_chk_l(h >= 0, "Fcreate succeeded", h);
            if (h >= 0) {
                while (total < BIGSIZE) {
                    chunk = BIGSIZE - total;
                    if (chunk > BUFSIZE)
                        chunk = BUFSIZE;
                    fill_pattern(iobuf, chunk, seed + (unsigned long)total);
                    if (Fwrite((short)h, chunk, iobuf) != chunk)
                        break;
                    total += chunk;
                }
                fw_chk_l(total == BIGSIZE, "all 1 MB written", total);
                Fclose((short)h);

                h = Fopen(TMPDIR "\\BIG.DAT", 0);
                fw_chk_l(h >= 0, "Fopen succeeded", h);
                if (h >= 0) {
                    int ok = 1;
                    fw_chk_l(Fseek(0, (short)h, 2) == BIGSIZE,
                             "file size is 1 MB", 0);
                    Fseek(0, (short)h, 0);
                    total = 0;
                    while (total < BIGSIZE) {
                        chunk = BIGSIZE - total;
                        if (chunk > BUFSIZE)
                            chunk = BUFSIZE;
                        if (Fread((short)h, chunk, iobuf) != chunk) {
                            ok = 0;
                            break;
                        }
                        if (!check_pattern(iobuf, chunk,
                                           seed + (unsigned long)total)) {
                            ok = 0;
                            break;
                        }
                        total += chunk;
                    }
                    fw_chk(ok, "all data verified against the pattern");
                    Fclose((short)h);
                }
            }
            /* TEARDOWN: remove the large file immediately */
            r = Fdelete(TMPDIR "\\BIG.DAT");
            fw_chk_l(r == 0, "large file deleted", r);
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-140", "Tgetdate()/Tgettime() return well-formed "
                "values")) {
        unsigned int d = (unsigned int)Tgetdate();
        unsigned int t = (unsigned int)Tgettime();
        fw_logf("  info: date=0x%04x time=0x%04x", d, t);
        fw_chk(((d >> 5) & 0x0f) >= 1 && ((d >> 5) & 0x0f) <= 12,
               "month in 1..12");
        fw_chk((d & 0x1f) >= 1 && (d & 0x1f) <= 31, "day in 1..31");
        fw_chk((t >> 11) <= 23, "hour in 0..23");
        fw_chk(((t >> 5) & 0x3f) <= 59, "minute in 0..59");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("dos-150", "cleanup verification: the temporary "
                "directory is empty (all cases cleaned up after "
                "themselves)")) {
        _DTA dta, *olddta;
        int leftover = 0;

        olddta = Fgetdta();
        Fsetdta(&dta);
        r = Fsfirst(TMPDIR "\\*.*", 0x37);      /* everything incl. dirs */
        while (r == 0) {
            if (dta.dta_name[0] != '.') {
                leftover++;
                fw_logf("  leftover: '%s'", dta.dta_name);
            }
            r = Fsnext();
        }
        Fsetdta(olddta);
        fw_chk_l(leftover == 0, "no files left in the test directory",
                 leftover);
        fw_end();
    }

    /* TEARDOWN (suite level): remove the temporary directory and the
     * shared I/O buffer; this also runs when only a single case was
     * selected, so nothing is ever left behind */
    (void)Ddelete(TMPDIR);
    Mfree(iobuf);

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
