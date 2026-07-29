/*
 * sysinfo.c - system information detection for the integration tests
 *
 * Detects the machine type (cookie jar), memory size (phystop /
 * ramtop system variables), the TOS version and vendor (OS header),
 * whether the program runs under an emulator (NatFeats interface),
 * and whether the Line-A interface is available.
 *
 * All accesses to protected low memory happen inside one Supexec()
 * call, so this works from user mode on every TOS.
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <string.h>
#include "testfw.h"

SYSINFO fw_si;

unsigned char *fw_la_base;
unsigned char *fw_la_fonts;
unsigned char *fw_la_funcs;

/* pointers filled in by la_init_safe() in natfeat.S */
#ifndef __mcoldfire__
extern unsigned char *la_init_base;
extern unsigned char *la_init_fonts;
extern unsigned char *la_init_funcs;
#else
/*
 * FireBee (ColdFire) stubs: the 68k assembler module natfeat.S is
 * compiled out on ColdFire and none of its code is ever executed on
 * the FireBee.  NatFeats and Line-A based verification are reported
 * as unavailable, so the depending test cases are skipped with a
 * documented reason.
 */
unsigned char *la_init_base;
unsigned char *la_init_fonts;
unsigned char *la_init_funcs;

long nf_detect(void)            { return 0; }
long nf_id(const char *name)    { (void)name; return 0; }
long nf_call(long id, ...)      { (void)id; return 0; }
long la_init_safe(void)         { return 0; }
#endif

/* cookie tags */
#define TAG_MCH 0x5f4d4348L     /* '_MCH' */
#define TAG_CPU 0x5f435055L     /* '_CPU' */
#define TAG_VDO 0x5f56444fL     /* '_VDO' */
#define TAG_SND 0x5f534e44L     /* '_SND' */
#define TAG_FPU 0x5f465055L     /* '_FPU' */

/* system variables */
#define SV_PHYSTOP  0x42eL      /* physical top of ST-RAM */
#define SV_SYSBASE  0x4f2L      /* pointer to the OS header */
#define SV_P_COOKIES 0x5a0L     /* pointer to the cookie jar */
#define SV_RAMTOP   0x5a4L      /* top of alternate (TT-)RAM */
#define SV_RAMVALID 0x5a8L      /* magic validating ramtop */
#define RAMVALID_MAGIC 0x1357bd13L

/* OS header offsets */
#define OS_VERSION  0x02        /* WORD: TOS version */
#define OS_DATE     0x18        /* LONG: build date */
#define OS_DUMMY    0x2c        /* LONG: 'ETOS' on EmuTOS */
#define ETOS_MAGIC  0x45544f53L /* 'ETOS' */

/* results of the supervisor-mode probe */
static struct {
    unsigned long phystop;
    unsigned long ttram;
    unsigned short tos_version;
    unsigned long tos_date;
    long is_emutos;
    long nf_present;
    long nf_id_name;            /* NF_NAME feature id */
    long nf_id_stderr;          /* NF_STDERR feature id */
    long nf_id_shutdown;        /* NF_SHUTDOWN feature id */
    char emu_name[64];
    long cookies[5];            /* MCH CPU VDO SND FPU */
    long have[5];
} probe;

static long probe_super(void)
{
    const unsigned char *hdr;
    const long *jar;
    int i;

    probe.phystop = *(volatile unsigned long *)SV_PHYSTOP;

    /* alternate RAM is only reported when ramvalid holds the magic */
    probe.ttram = 0;
    if (*(volatile unsigned long *)SV_RAMVALID == RAMVALID_MAGIC) {
        unsigned long top = *(volatile unsigned long *)SV_RAMTOP;
        if (top > 0x01000000UL)             /* alt-RAM lives above 16MB */
            probe.ttram = top - 0x01000000UL;
    }

    /* TOS version and vendor from the OS header */
    hdr = *(unsigned char * volatile *)SV_SYSBASE;
    probe.tos_version = *(const unsigned short *)(hdr + OS_VERSION);
    probe.tos_date = *(const unsigned long *)(hdr + OS_DATE);
    probe.is_emutos = (*(const unsigned long *)(hdr + OS_DUMMY) == ETOS_MAGIC);

    /* walk the cookie jar (may be absent on TOS < 1.06) */
    for (i = 0; i < 5; i++)
        probe.have[i] = 0;
    jar = *(const long * volatile *)SV_P_COOKIES;
    if (jar) {
        for ( ; jar[0]; jar += 2) {
            long tag = jar[0], val = jar[1];
            switch (tag) {
            case TAG_MCH: probe.cookies[0] = val; probe.have[0] = 1; break;
            case TAG_CPU: probe.cookies[1] = val; probe.have[1] = 1; break;
            case TAG_VDO: probe.cookies[2] = val; probe.have[2] = 1; break;
            case TAG_SND: probe.cookies[3] = val; probe.have[3] = 1; break;
            case TAG_FPU: probe.cookies[4] = val; probe.have[4] = 1; break;
            default: break;
            }
        }
    }

    /* emulator detection through the NatFeats interface */
    probe.nf_present = nf_detect();
    probe.emu_name[0] = '\0';
    probe.nf_id_name = probe.nf_id_stderr = probe.nf_id_shutdown = 0;
    if (probe.nf_present) {
        probe.nf_id_name = nf_id("NF_NAME");
        probe.nf_id_stderr = nf_id("NF_STDERR");
        probe.nf_id_shutdown = nf_id("NF_SHUTDOWN");
        if (probe.nf_id_name) {
            /* subid 1 = emulator name including version */
            long n = nf_call(probe.nf_id_name | 1, probe.emu_name,
                             (long)sizeof(probe.emu_name) - 1);
            if (n < 0)
                n = 0;
            if (n > (long)sizeof(probe.emu_name) - 1)
                n = sizeof(probe.emu_name) - 1;
            probe.emu_name[n] = '\0';
        }
    }

    return 0;
}

void si_detect(void)
{
    memset(&fw_si, 0, sizeof(fw_si));

    Supexec(probe_super);

    fw_si.stram = probe.phystop;
    fw_si.ttram = probe.ttram;
    fw_si.tos_version = probe.tos_version;
    fw_si.tos_date = probe.tos_date;
    fw_si.is_emutos = (int)probe.is_emutos;
    fw_si.emulated = (int)probe.nf_present;
    strcpy(fw_si.emu_name, probe.emu_name);

    fw_si.mch = probe.cookies[0]; fw_si.has_mch = (int)probe.have[0];
    fw_si.cpu = probe.cookies[1]; fw_si.has_cpu = (int)probe.have[1];
    fw_si.vdo = probe.cookies[2]; fw_si.has_vdo = (int)probe.have[2];
    fw_si.snd = probe.cookies[3]; fw_si.has_snd = (int)probe.have[3];
    fw_si.fpu = probe.cookies[4]; fw_si.has_fpu = (int)probe.have[4];

    fw_si.rez = Getrez();

    /* Line-A initialisation (guarded against unsupported TOS) */
    fw_si.has_linea = (int)Supexec(la_init_safe);
    if (fw_si.has_linea) {
        fw_la_base = la_init_base;
        fw_la_fonts = la_init_fonts;
        fw_la_funcs = la_init_funcs;
        fw_si.font_h = LA_UW(LA_V_CEL_HT);
    }
}

const char *si_machine_name(void)
{
    if (!fw_si.has_mch)
        return "unknown (no _MCH cookie, assuming Atari ST)";
    switch (fw_si.mch) {
    case 0x00000000L: return "Atari ST";
    case 0x00010000L: return "Atari STe";
    case 0x00010010L: return "Atari Mega STe";
    case 0x00020000L: return "Atari TT";
    case 0x00030000L: return "Atari Falcon";
    case 0x00040000L: return "Milan";
    case 0x00050000L: return "ARAnyM";
    case 0xffffffffL: return "no ST hardware (FireBee or other)";
    default:          return "unknown machine";
    }
}

/* -------------------- user mode NatFeats wrappers -------------------- */

static const char *nfprint_text;

static long nfprint_super(void)
{
    return nf_call(probe.nf_id_stderr, nfprint_text);
}

static long nfshutdown_super(void)
{
    return nf_call(probe.nf_id_shutdown);
}

int fw_nf_present(void)
{
    return (int)probe.nf_present;
}

void fw_nf_stderr(const char *s)
{
    if (probe.nf_present && probe.nf_id_stderr) {
        nfprint_text = s;
        Supexec(nfprint_super);
    }
}

void fw_nf_shutdown(void)
{
    if (probe.nf_present && probe.nf_id_shutdown)
        Supexec(nfshutdown_super);
}
