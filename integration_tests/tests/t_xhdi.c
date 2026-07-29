/*
 * t_xhdi.c - integration tests for the XHDI hard disk driver interface
 *
 * XHDI (eXtended Hard Disk driver Interface) is an optional interface
 * published through the 'XHDI' cookie; the cookie value points to a
 * dispatcher preceded by the magic longword 0x27011992.  Availability
 * is detected AT RUN TIME: when the cookie (or the magic) is missing,
 * every test case is skipped with a documented reason.  Cases that
 * need an XHDI-managed device (a real hard disk, e.g. a Hatari
 * ACSI/SCSI/IDE image) skip when only GEMDOS-HD or floppy drives
 * exist.
 *
 * All XHDI calls use the word-packed XHDI stack layout (see the
 * xhdi_call shim in natfeat.S) and run in supervisor mode through
 * Supexec(), as the XHDI specification requires.
 *
 * Reference: https://freemint.github.io/tos.hyp/en/xhdi.html
 *
 * Command line: '-l' lists the test cases without running them,
 * '-h' prints usage, a case id as argument runs only that case.
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <string.h>
#include "testfw.h"

/* XHDI opcodes (XHDI specification 1.30) */
#define XHGETVERSION    0
#define XHINQTARGET     1
#define XHDRVMAP        6
#define XHINQDEV        7
#define XHREADWRITE     10
#define XHGETCAPACITY   14
#define XHDOSLIMITS     17

/* XHDOSLimits selectors */
#define XH_DL_SECSIZ    0
#define XH_DL_CLUSTS    5
#define XH_DL_DRIVES    7

#define XHDI_MAGIC      0x27011992UL
#define TAG_XHDI        0x58484449L     /* 'XHDI' */

typedef unsigned short UW;
typedef unsigned long UL;

/* the XHDI dispatcher found through the cookie jar (NULL if absent) */
static unsigned char *xhdi_vec;

/* ------------------------------------------------------------------ */
/* cookie lookup and supervisor-mode call plumbing                     */
/* ------------------------------------------------------------------ */

static volatile long cookie_val;
static long find_xhdi_super(void)
{
    const long *jar = *(const long * volatile *)0x5a0L;

    cookie_val = 0;
    if (jar)
        for ( ; jar[0]; jar += 2)
            if (jar[0] == TAG_XHDI) {
                cookie_val = jar[1];
                break;
            }
    return 0;
}

/* argument block passed to the xhdi_call() shim; the m68k ABI packs
 * these structs on 2-byte boundaries, exactly like the XHDI stack
 * layout.  Every block is padded to the 24 bytes the shim copies. */
static union {
    struct { UW op; } getversion;
    struct { UW op; UW major; UW minor;
             UL *blocksize; UL *deviceflags; char *productname; } inqtarget;
    struct { UW op; } drvmap;
    struct { UW op; UW drv;
             UW *major; UW *minor; UL *start; void *bpb; } inqdev;
    struct { UW op; UW major; UW minor; UW rw; UL sector;
             UW count; void *buf; } readwrite;
    struct { UW op; UW major; UW minor;
             UL *blocks; UL *blocksize; } getcapacity;
    struct { UW op; UW which; UL limit; } doslimits;
    unsigned char pad[24];
} xa;

static long xhdi_super(void)
{
    return xhdi_call(xhdi_vec, &xa);
}

/* run the prepared XHDI call in supervisor mode */
static long xhdi_do(void)
{
    return Supexec(xhdi_super);
}

/* runtime availability: cookie present with valid magic; the ColdFire
 * build cannot invoke XHDI through the 68k call shim */
#ifdef __mcoldfire__
#define XHDI_USABLE()  0
#define XHDI_SKIP_REASON \
    "the ColdFire test build cannot invoke XHDI through the 68k call shim"
#else
#define XHDI_USABLE() \
    (xhdi_vec != NULL && *(unsigned long *)(xhdi_vec - 4) == XHDI_MAGIC)
#define XHDI_SKIP_REASON \
    "XHDI is not available on this TOS (no valid 'XHDI' cookie)"
#endif

int main(int argc, char *argv[])
{
    int fails;
    long r;
    unsigned long drvmap = 0;
    int drv = -1;                       /* first XHDI-managed drive */
    UW dev_major = 0, dev_minor = 0;    /* its device address */
    int have_dev = 0;

    fw_options(argc, argv);
    fw_init("XHDI", "XHDI hard disk driver interface "
            "(runtime-detected, skipped when unavailable)", NULL);

    /* SETUP (suite level): locate the XHDI cookie */
    Supexec(find_xhdi_super);
    xhdi_vec = (unsigned char *)cookie_val;

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-010", "the XHDI cookie exists and points to a "
                "dispatcher carrying the 0x27011992 magic (runtime "
                "detection)")) {
        if (!xhdi_vec) {
            fw_skipf("no 'XHDI' cookie: this TOS installs no XHDI "
                     "driver; all XHDI tests are not applicable");
        } else {
            fw_chk_l(((long)xhdi_vec & 1) == 0,
                     "dispatcher address is even", (long)xhdi_vec);
            fw_chk_l(*(unsigned long *)(xhdi_vec - 4) == XHDI_MAGIC,
                     "magic longword precedes the dispatcher",
                     *(long *)(xhdi_vec - 4));
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-020", "XHGetVersion() reports an XHDI protocol "
                "version of at least 1.10")) {
        if (!XHDI_USABLE()) {
            fw_skipf(XHDI_SKIP_REASON);
        } else {
            memset(&xa, 0, sizeof(xa));
            xa.getversion.op = XHGETVERSION;
            r = xhdi_do();
            fw_logf("  info: XHDI version 0x%04lx (%ld.%02lx)", r,
                    (r >> 8) & 0xff, r & 0xff);
            fw_chk_l(r >= 0x110, "version >= 0x110", r);
            fw_end();
        }
    }

    /* SETUP for the device cases: fetch the XHDI drive map and pick
     * the first XHDI-managed drive (if any) */
    drv = -1;
    if (XHDI_USABLE()) {
        memset(&xa, 0, sizeof(xa));
        xa.drvmap.op = XHDRVMAP;
        drvmap = (unsigned long)xhdi_do();
        for (drv = 2; drv < 32; drv++)  /* floppies are never XHDI */
            if (drvmap & (1UL << drv))
                break;
        if (drv >= 32)
            drv = -1;
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-030", "XHDrvMap() returns the map of XHDI-managed "
                "drives (never the floppies)")) {
        if (!XHDI_USABLE()) {
            fw_skipf(XHDI_SKIP_REASON);
        } else {
            fw_logf("  info: XHDrvMap=0x%08lx, BIOS Drvmap=0x%08lx",
                    drvmap, Drvmap());
            fw_chk_l((drvmap & 3) == 0, "floppy drives A:/B: are not "
                     "XHDI-managed", drvmap);
            fw_chk_l((drvmap & ~(unsigned long)Drvmap()) == 0,
                     "every XHDI drive is also a BIOS drive", drvmap);
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-040", "XHInqDev() maps an XHDI drive letter to "
                "its device (major/minor) and partition start")) {
        if (!XHDI_USABLE()) {
            fw_skipf(XHDI_SKIP_REASON);
        } else if (drv < 0) {
            fw_skipf("no XHDI-managed drive present (only floppy/"
                     "GEMDOS-HD drives on this setup); boot from a "
                     "hard disk image to run this case");
        } else {
            UW major = 0xffff, minor = 0xffff;
            UL start = 0;
            memset(&xa, 0, sizeof(xa));
            xa.inqdev.op = XHINQDEV;
            xa.inqdev.drv = (UW)drv;
            xa.inqdev.major = &major;
            xa.inqdev.minor = &minor;
            xa.inqdev.start = &start;
            xa.inqdev.bpb = NULL;
            r = xhdi_do();
            fw_logf("  info: drive %c: -> device %u.%u, partition start "
                    "sector %lu", 'A' + drv, major, minor, start);
            fw_chk_l(r == 0, "XHInqDev succeeded", r);
            fw_chk_l(start > 0, "partition starts past the root sector",
                     (long)start);
            if (r == 0) {
                dev_major = major;
                dev_minor = minor;
                have_dev = 1;
            }
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-050", "XHInqTarget() reports block size, flags "
                "and product name of the device")) {
        if (!have_dev) {
            fw_skipf("no XHDI device available (see xhdi-040)");
        } else {
            UL blocksize = 0, flags = 0;
            char name[36];
            memset(name, 0, sizeof(name));
            memset(&xa, 0, sizeof(xa));
            xa.inqtarget.op = XHINQTARGET;
            xa.inqtarget.major = dev_major;
            xa.inqtarget.minor = dev_minor;
            xa.inqtarget.blocksize = &blocksize;
            xa.inqtarget.deviceflags = &flags;
            xa.inqtarget.productname = name;
            r = xhdi_do();
            fw_logf("  info: blocksize=%lu flags=0x%08lx product='%s'",
                    blocksize, flags, name);
            fw_chk_l(r == 0, "XHInqTarget succeeded", r);
            fw_chk_l(blocksize >= 512, "block size is at least 512",
                     (long)blocksize);
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-060", "XHGetCapacity() reports a plausible device "
                "capacity")) {
        if (!have_dev) {
            fw_skipf("no XHDI device available (see xhdi-040)");
        } else {
            UL blocks = 0, blocksize = 0;
            memset(&xa, 0, sizeof(xa));
            xa.getcapacity.op = XHGETCAPACITY;
            xa.getcapacity.major = dev_major;
            xa.getcapacity.minor = dev_minor;
            xa.getcapacity.blocks = &blocks;
            xa.getcapacity.blocksize = &blocksize;
            r = xhdi_do();
            fw_logf("  info: %lu blocks of %lu bytes (%lu MB)",
                    blocks, blocksize,
                    blocks / 2048 * (blocksize / 512));
            fw_chk_l(r == 0, "XHGetCapacity succeeded", r);
            fw_chk_l(blocks > 0, "capacity is non-zero", (long)blocks);
            fw_chk_l(blocksize >= 512, "block size is at least 512",
                     (long)blocksize);
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-070", "XHReadWrite() reads the root sector of the "
                "device (read-only) and a partition table is "
                "recognisable in it")) {
        if (!have_dev) {
            fw_skipf("no XHDI device available (see xhdi-040)");
        } else {
            /* SETUP: buffer filled with a marker to detect the read */
            static unsigned char sect[512];
            memset(sect, 0xa5, sizeof(sect));

            memset(&xa, 0, sizeof(xa));
            xa.readwrite.op = XHREADWRITE;
            xa.readwrite.major = dev_major;
            xa.readwrite.minor = dev_minor;
            xa.readwrite.rw = 0;                /* 0 = read */
            xa.readwrite.sector = 0;
            xa.readwrite.count = 1;
            xa.readwrite.buf = sect;
            r = xhdi_do();
            fw_chk_l(r == 0, "reading sector 0 succeeded", r);
            if (r == 0) {
                int is_mbr = (sect[510] == 0x55 && sect[511] == 0xaa);
                /* Atari root sector: partition 1 entry at 0x1C6:
                 * flag bit 0 set and a printable 3-character id */
                int is_atari = (sect[0x1c6] & 0x01)
                    && sect[0x1c7] >= 'A' && sect[0x1c7] <= 'Z';
                fw_logf("  info: root sector looks like: %s",
                        is_mbr ? "DOS MBR" :
                        is_atari ? "Atari partition table" : "unknown");
                fw_chk(is_mbr || is_atari,
                       "MBR signature or Atari partition entry found");
            }
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xhdi-080", "XHDOSLimits() reports sane filesystem "
                "limits")) {
        if (!XHDI_USABLE()) {
            fw_skipf(XHDI_SKIP_REASON);
        } else {
            long secsiz, clusts, drives;
            memset(&xa, 0, sizeof(xa));
            xa.doslimits.op = XHDOSLIMITS;
            xa.doslimits.which = XH_DL_SECSIZ;
            xa.doslimits.limit = 0;             /* 0 = inquire */
            secsiz = xhdi_do();
            memset(&xa, 0, sizeof(xa));
            xa.doslimits.op = XHDOSLIMITS;
            xa.doslimits.which = XH_DL_CLUSTS;
            clusts = xhdi_do();
            memset(&xa, 0, sizeof(xa));
            xa.doslimits.op = XHDOSLIMITS;
            xa.doslimits.which = XH_DL_DRIVES;
            drives = xhdi_do();
            fw_logf("  info: max sector size %ld, max FAT16 clusters "
                    "%ld, max drives %ld", secsiz, clusts, drives);
            fw_chk_l(secsiz >= 512, "max sector size >= 512", secsiz);
            fw_chk_l(clusts >= 32767, "max FAT16 clusters >= 32767",
                     clusts);
            fw_chk_l(drives >= 16, "at least 16 drives supported",
                     drives);
            fw_end();
        }
    }

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
