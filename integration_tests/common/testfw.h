/*
 * testfw.h - test framework for the EmuTOS integration test suite
 *
 * The framework provides:
 *  - system information detection (machine type, RAM size, emulator,
 *    TOS version), logged in the header of every suite
 *  - a log file on storage (TESTLOG.TXT by default) with detailed results,
 *    plus terse progress output on the screen
 *  - PASS / FAIL / SKIP bookkeeping per test case
 *
 * Every test case is started with fw_case(id, description) - the
 * description is mandatory and states what the case is testing.
 * fw_case() returns non-zero when the case body should be executed;
 * test code must be written as
 *
 *     if (fw_case("id", "description")) {
 *         ...checks...
 *         fw_end();               (or fw_skipf(reason))
 *     }
 *
 * so that a single case can be selected from the command line and
 * that the cases can be listed without being executed (see
 * fw_options()).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#ifndef TESTFW_H
#define TESTFW_H

#include <stddef.h>             /* NULL */

/* ---------------------------------------------------------------------- */
/* system information                                                      */
/* ---------------------------------------------------------------------- */

typedef struct {
    /* cookie jar values; has_* is 0 when the cookie is absent */
    long mch;  int has_mch;         /* _MCH machine type */
    long cpu;  int has_cpu;         /* _CPU cpu type */
    long vdo;  int has_vdo;         /* _VDO video hardware */
    long snd;  int has_snd;         /* _SND sound hardware */
    long fpu;  int has_fpu;         /* _FPU fpu type */

    unsigned long stram;            /* ST-RAM size in bytes (phystop) */
    unsigned long ttram;            /* TT-RAM size in bytes (0 if none) */

    int  emulated;                  /* 1 if NatFeats found (emulator) */
    char emu_name[64];              /* emulator name from NF_NAME */

    unsigned short tos_version;     /* os_version from the OS header */
    unsigned long  tos_date;        /* os_date from the OS header */
    int  is_emutos;                 /* 1 if 'ETOS' signature found */

    int  rez;                       /* Getrez() at fw_init time */
    int  font_h;                    /* console font height (Line-A), 0=unknown */

    int  has_linea;                 /* 1 if the Line-A init opcode works */
} SYSINFO;

extern SYSINFO fw_si;

/* Line-A pointers, valid when fw_si.has_linea != 0 */
extern unsigned char *fw_la_base;   /* Line-A variable base (points at v_planes) */
extern unsigned char *fw_la_fonts;  /* system font header array */
extern unsigned char *fw_la_funcs;  /* Line-A function vector array */

/* accessors for Line-A variables at documented offsets from fw_la_base */
#define LA_W(off)   (*(volatile short *)(fw_la_base + (off)))
#define LA_UW(off)  (*(volatile unsigned short *)(fw_la_base + (off)))
#define LA_L(off)   (*(volatile long *)(fw_la_base + (off)))
#define LA_B(off)   (*(volatile unsigned char *)(fw_la_base + (off)))

/* documented Line-A variable offsets (negative = "system" variables) */
#define LA_V_CEL_HT   (-46)         /* character cell height */
#define LA_V_CEL_MX   (-44)         /* columns on screen - 1 */
#define LA_V_CEL_MY   (-42)         /* rows on screen - 1 */
#define LA_V_CEL_WR   (-40)         /* bytes per character row */
#define LA_V_COL_BG   (-38)         /* console background colour */
#define LA_V_COL_FG   (-36)         /* console foreground colour */
#define LA_V_CUR_AD   (-34)         /* long: cursor screen address */
#define LA_V_CUR_OF   (-30)         /* cursor offset from screen start */
#define LA_V_CUR_CX   (-28)         /* cursor column */
#define LA_V_CUR_CY   (-26)         /* cursor row */
#define LA_V_FNT_AD   (-22)         /* long: current console font data */
#define LA_V_FNT_ND   (-18)         /* last ASCII code in font */
#define LA_V_FNT_ST   (-16)         /* first ASCII code in font */
#define LA_V_FNT_WR   (-14)         /* font form width in bytes */
#define LA_V_REZ_HZ   (-12)         /* horizontal pixel resolution */
#define LA_V_OFF_AD   (-10)         /* long: font offset table */
#define LA_V_STAT_0    (-6)         /* byte: console status bits */
#define LA_V_REZ_VT    (-4)         /* vertical pixel resolution */
#define LA_BYTES_LIN   (-2)         /* bytes per scan line */

#define LA_VPLANES      (0)         /* number of bit planes */
#define LA_VWRAP        (2)         /* bytes per scan line */
#define LA_CONTRL       (4)         /* long: ptr to CONTRL array */
#define LA_INTIN        (8)         /* long: ptr to INTIN array */
#define LA_PTSIN       (12)         /* long: ptr to PTSIN array */
#define LA_INTOUT      (16)         /* long: ptr to INTOUT array */
#define LA_PTSOUT      (20)         /* long: ptr to PTSOUT array */
#define LA_COLBIT0     (24)         /* colour bit for plane 0 */
#define LA_COLBIT1     (26)
#define LA_COLBIT2     (28)
#define LA_COLBIT3     (30)
#define LA_LSTLIN      (32)         /* last-line flag for line drawing */
#define LA_LNMASK      (34)         /* line style mask */
#define LA_WMODE       (36)         /* writing mode */
#define LA_X1          (38)
#define LA_Y1          (40)
#define LA_X2          (42)
#define LA_Y2          (44)
#define LA_PATPTR      (46)         /* long: fill pattern pointer */
#define LA_PATMSK      (50)         /* fill pattern mask */
#define LA_MFILL       (52)         /* multi-plane fill flag */
#define LA_CLIP        (54)         /* clipping flag */
#define LA_XMINCL      (56)
#define LA_YMINCL      (58)
#define LA_XMAXCL      (60)
#define LA_YMAXCL      (62)

/* v_stat_0 bits (Atari documented) */
#define LA_M_CFLASH   0x01          /* cursor flash enabled */
#define LA_M_CVIS     0x04          /* cursor visible */

/* ---------------------------------------------------------------------- */
/* NatFeats helpers (implemented in natfeat.S + sysinfo.c)                 */
/* ---------------------------------------------------------------------- */

/* raw primitives; MUST be executed in supervisor mode (use Supexec) */
long nf_detect(void);               /* 1 if NatFeats interface present */
long nf_id(const char *name);       /* feature name -> feature id (0=none) */
long nf_call(long id, ...);         /* invoke a native feature */

/* safe Line-A initialisation; catches the exception if Line-A
 * is not supported (returns 0 then).  Called by fw_init(). */
long la_init_safe(void);

/* invoke an XHDI dispatcher (word-packed stack layout) with a
 * prepared argument block of at least 24 bytes; supervisor mode
 * only (wrap with Supexec) - see xhdicall.S */
long xhdi_call(void *vec, const void *args);

/* user-mode convenience wrappers (route through Supexec) */
int  fw_nf_present(void);           /* 1 if NatFeats detected */
void fw_nf_stderr(const char *s);   /* print to emulator console, if possible */
void fw_nf_shutdown(void);          /* power off the emulator, if possible */

/* detect system information (called by fw_init) */
void si_detect(void);
/* human readable machine name for fw_si.mch */
const char *si_machine_name(void);

/* ---------------------------------------------------------------------- */
/* framework                                                               */
/* ---------------------------------------------------------------------- */

/* parse the test binary command line, BEFORE fw_init():
 *   -l | --list      list all test cases without running them
 *   -h | --help      print a usage summary and exit
 *   <case-id>        run only the named test case
 * without arguments all test cases are run (the default) */
void fw_options(int argc, char *argv[]);

/* initialise the framework: detect system information, open the log
 * file (append) and write the suite header.  logname==NULL selects the
 * default TESTLOG.TXT in the current directory. */
void fw_init(const char *suite, const char *suite_desc, const char *logname);

/* begin a test case; desc documents what the case is testing
 * (mandatory).  Returns non-zero when the case body must be executed;
 * returns 0 in list mode (the case is only listed) and when another
 * case was selected on the command line. */
int  fw_case(const char *id, const char *desc);

/* record one named check inside the current case; returns cond */
int  fw_chk(int cond, const char *what);
/* same, but also logs an observed long value */
int  fw_chk_l(int cond, const char *what, long observed);

/* explicit failure with a formatted reason */
void fw_failf(const char *fmt, ...);

/* skip the current case, documenting the reason in the log */
void fw_skipf(const char *fmt, ...);

/* finish the current case: PASS if no check failed */
void fw_end(void);

/* free-format detail line, log file only */
void fw_logf(const char *fmt, ...);

/* raw text to the screen only (VT-52 sequences allowed) */
void fw_print(const char *s);

/* finish the suite: write the summary, close the log.
 * Returns the number of failed cases (suitable for Pterm()). */
int  fw_done(void);

/* temporarily close/reopen the log file, so that a child process
 * started with Pexec() can append to the same file safely */
void fw_log_suspend(void);
void fw_log_resume(void);

/* counters, readable by the suites */
extern int fw_num_pass, fw_num_fail, fw_num_skip;

#endif /* TESTFW_H */
