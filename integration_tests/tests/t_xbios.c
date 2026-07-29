/*
 * t_xbios.c - integration tests for the XBIOS (trap #14)
 *
 * Tests screen inquiry functions, palette handling, the pseudo random
 * generator, Supexec, keyboard configuration, I/O record and key table
 * pointers, the real time clock reading and machine specific calls
 * (which are skipped, with the reason documented, on machines that do
 * not have the corresponding hardware).
 *
 * Command line: '-l' lists the test cases without running them,
 * a case id as argument runs only that case (see fw_options()).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <mint/falcon.h>        /* VgetMonitor */
#include "testfw.h"

#define MCH_STE     0x00010000L
#define MCH_MSTE    0x00010010L
#define MCH_TT      0x00020000L
#define MCH_FALCON  0x00030000L

#define SUPEXEC_MAGIC 0x12345678L

static long supexec_probe(void)
{
    /* reading protected low memory proves supervisor mode: this
     * would bus-error in user mode on real hardware */
    unsigned long pt = *(volatile unsigned long *)0x42eL;
    if (pt == 0)
        return 0;
    return SUPEXEC_MAGIC;
}

/* read a system variable from supervisor mode */
static volatile unsigned long sv_value;
static long sv_addr;
static long read_sv_super(void)
{
    sv_value = *(volatile unsigned long *)sv_addr;
    return 0;
}

int main(int argc, char *argv[])
{
    int fails;

    fw_options(argc, argv);
    fw_init("XBIOS", "XBIOS trap #14 functions", NULL);

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-010", "Getrez() returns a defined resolution "
                "code")) {
        long rez = Getrez();
        fw_chk_l(rez >= 0 && rez <= 7, "Getrez() in range 0..7", rez);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-020", "Physbase()/Logbase() return valid screen "
                "addresses inside RAM")) {
        long phys = (long)Physbase();
        long log = (long)Logbase();
        fw_chk_l(phys != 0 && (phys & 1) == 0,
                 "Physbase() even and non-null", phys);
        fw_chk_l(log != 0 && (log & 1) == 0, "Logbase() even and non-null",
                 log);
        fw_chk_l((unsigned long)phys < fw_si.stram + fw_si.ttram
                 + 0x01000000UL, "Physbase() below the top of RAM", phys);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-030", "screen size from Line-A matches the "
                "Getrez() resolution class")) {
        if (fw_si.has_linea) {
            int hz = LA_UW(LA_V_REZ_HZ), vt = LA_UW(LA_V_REZ_VT);
            /* the classic Getrez()<->geometry mapping only holds for
             * the ST/STE shifter (_VDO 0/1); TT and Falcon reuse the
             * same codes for different video modes */
            int st_video = !fw_si.has_vdo || (fw_si.vdo >> 16) <= 1;
            fw_chk_l(hz >= 320 && hz <= 2048, "plausible horizontal size",
                     hz);
            fw_chk_l(vt >= 200 && vt <= 2048, "plausible vertical size",
                     vt);
            if (st_video && Getrez() == 0)
                fw_chk_l(hz == 320, "rez 0 (ST low) is 320 pixels wide",
                         hz);
            if (st_video && Getrez() == 1)
                fw_chk_l(hz == 640, "rez 1 (ST medium) is 640 pixels wide",
                         hz);
            if (st_video && Getrez() == 2)
                fw_chk(hz == 640 && vt == 400,
                       "rez 2 (ST high) is 640x400");
            if (!st_video)
                fw_logf("  info: TT/Falcon video (_VDO=0x%08lx), geometry "
                        "mapping checks not applicable", fw_si.vdo);
            fw_end();
        } else {
            fw_skipf("Line-A not available to verify the screen "
                     "dimensions");
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-040", "Setcolor() reads and writes palette entry "
                "15 (original colour restored afterwards)")) {
        if (fw_si.has_vdo && (fw_si.vdo >> 16) > 3) {
            fw_skipf("unknown video hardware (_VDO=0x%08lx), palette "
                     "register semantics undefined", fw_si.vdo);
        } else {
            /* value 0x421 is valid for both the ST (3x3 bit) and the
             * STE/TT (3x4 bit) palette encodings */
            int mask = (fw_si.has_mch && fw_si.mch >= MCH_STE)
                       ? 0xfff : 0x777;
            /* SETUP: remember the original colour */
            long orig = Setcolor(15, -1);
            long back;
            fw_chk_l(orig >= 0, "inquiry returned a colour value", orig);
            (void)Setcolor(15, 0x421);
            back = Setcolor(15, -1);
            fw_chk_l((back & mask) == 0x421,
                     "written colour reads back (masked)", back);
            /* TEARDOWN: restore the original palette entry */
            (void)Setcolor(15, (short)orig);
            fw_chk_l((Setcolor(15, -1) & mask) == (orig & mask),
                     "original colour restored", Setcolor(15, -1));
            fw_end();
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-050", "Random() yields varying 24 bit values")) {
        long r1 = Random(), r2 = Random(), r3 = Random();
        fw_chk_l((r1 & 0xff000000L) == 0, "high byte of result 1 clear",
                 r1);
        fw_chk_l((r2 & 0xff000000L) == 0, "high byte of result 2 clear",
                 r2);
        fw_chk(!(r1 == r2 && r2 == r3), "three successive values differ");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-060", "Supexec() executes a function in "
                "supervisor mode and passes its return value back")) {
        fw_chk_l(Supexec(supexec_probe) == SUPEXEC_MAGIC,
                 "probe read a protected system variable and returned "
                 "the magic value", Supexec(supexec_probe));
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-070", "Kbrate() reads and sets the key repeat "
                "rate (original rate restored afterwards)")) {
        /* SETUP: remember the original repeat configuration */
        long orig = Kbrate(-1, -1);
        long now;
        fw_chk_l(orig >= 0, "inquiry works", orig);
        (void)Kbrate(30, 5);
        now = Kbrate(-1, -1);
        fw_chk_l(now == ((30L << 8) | 5), "new rate reads back", now);
        /* TEARDOWN: restore the original repeat configuration */
        (void)Kbrate((int)((orig >> 8) & 0xff), (int)(orig & 0xff));
        fw_chk_l(Kbrate(-1, -1) == orig, "original rate restored",
                 Kbrate(-1, -1));
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-080", "Cursconf() reads and sets the cursor "
                "blink rate (original rate restored afterwards)")) {
        /* SETUP: remember the original blink rate */
        long orig = Cursconf(5, 0);
        long now;
        fw_chk_l(orig >= 0, "blink rate inquiry works", orig);
        (void)Cursconf(4, 42);
        now = Cursconf(5, 0);
        fw_chk_l(now == 42, "new blink rate reads back", now);
        /* TEARDOWN: restore the original blink rate */
        (void)Cursconf(4, (int)orig);
        fw_chk_l(Cursconf(5, 0) == orig, "original rate restored",
                 Cursconf(5, 0));
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-090", "Iorec(0) returns a plausible keyboard "
                "input record")) {
        /* IOREC: buffer pointer (long), size, head, tail, low, high */
        long p = (long)Iorec(0);
        fw_chk_l(p != 0 && (p & 1) == 0, "pointer even and non-null", p);
        if (p) {
            long buf = *(long *)p;
            short size = *(short *)(p + 4);
            fw_chk_l(buf != 0, "record buffer pointer non-null", buf);
            fw_chk_l(size > 0, "record buffer size positive", size);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-100", "Keytbl(-1,-1,-1) returns three valid key "
                "translation table pointers")) {
        long p = (long)Keytbl((void *)-1L, (void *)-1L, (void *)-1L);
        fw_chk_l(p != 0 && (p & 1) == 0,
                 "KEYTAB pointer even and non-null", p);
        if (p) {
            long *tab = (long *)p;
            fw_chk_l(tab[0] != 0, "unshift table non-null", tab[0]);
            fw_chk_l(tab[1] != 0, "shift table non-null", tab[1]);
            fw_chk_l(tab[2] != 0, "capslock table non-null", tab[2]);
        }
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-110", "Gettime() returns a well-formed "
                "date/time")) {
        unsigned long dt = (unsigned long)Gettime();
        unsigned int mon = (unsigned int)((dt >> 21) & 0x0f);
        unsigned int day = (unsigned int)((dt >> 16) & 0x1f);
        unsigned int hour = (unsigned int)((dt >> 11) & 0x1f);
        unsigned int mins = (unsigned int)((dt >> 5) & 0x3f);
        unsigned int secs = (unsigned int)(dt & 0x1f) * 2;
        fw_logf("  info: Gettime()=0x%08lx -> %u-%02u-%02u %02u:%02u:%02u",
                dt, (unsigned int)(dt >> 25) + 1980, mon, day,
                hour, mins, secs);
        fw_chk(mon >= 1 && mon <= 12, "month in 1..12");
        fw_chk(day >= 1 && day <= 31, "day in 1..31");
        fw_chk(hour <= 23, "hour in 0..23");
        fw_chk(mins <= 59, "minute in 0..59");
        fw_chk(secs <= 59, "second in 0..59");
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-120", "Vsync() waits for the vertical blank "
                "(_frclock system variable advances)")) {
        long f1, f2;
        sv_addr = 0x466L;               /* _frclock */
        Supexec(read_sv_super);
        f1 = (long)sv_value;
        Vsync();
        Vsync();
        Supexec(read_sv_super);
        f2 = (long)sv_value;
        fw_chk_l(f2 > f1, "_frclock increased across two Vsync()s",
                 f2 - f1);
        fw_end();
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-130", "Giaccess() reads a PSG sound chip "
                "register (read-only, register 7 mixer)")) {
        if (fw_si.has_snd && (fw_si.snd & 1)) { /* bit 0 = YM2149 */
            long v = Giaccess(0, 7);            /* read register 7 */
            fw_chk_l(v >= 0 && v <= 0xff,
                     "mixer register is an 8 bit value", v);
            fw_end();
        } else {
            fw_skipf("no PSG (YM2149) sound chip on this machine "
                     "(_SND=0x%08lx)", fw_si.has_snd ? fw_si.snd : 0L);
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-140", "EgetShift() reads the TT shifter mode "
                "register")) {
        if (fw_si.has_mch && fw_si.mch == MCH_TT) {
            long v = EgetShift();
            fw_chk_l(v >= 0, "EgetShift() returned a mode word", v);
            fw_end();
        } else {
            fw_skipf("TT shifter only exists on the Atari TT (this is "
                     "%s)", si_machine_name());
        }
    }

    /* --------------------------------------------------------------- */
    if (fw_case("xbios-150", "VgetMonitor() reports the attached "
                "monitor type on the Falcon")) {
        if (fw_si.has_mch && fw_si.mch == MCH_FALCON) {
            long v = VgetMonitor();
            fw_chk_l(v >= 0 && v <= 3,
                     "monitor type in the documented 0..3 range", v);
            fw_end();
        } else {
            fw_skipf("Videl monitor inquiry only exists on the Falcon "
                     "(this is %s)", si_machine_name());
        }
    }

    fails = fw_done();
    Pterm(fails);
    return fails;                       /* not reached */
}
