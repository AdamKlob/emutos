/*
 * testfw.c - test framework implementation
 *
 * Progress is written to the screen (GEMDOS console), detailed
 * results go to a log file on storage (default TESTLOG.TXT in the
 * current directory).  When the tests run under Hatari with a GEMDOS
 * hard disk, that file is directly readable by the host OS.  Log
 * lines are also mirrored to the emulator console via NF_STDERR
 * when NatFeats are available.
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "testfw.h"

int fw_num_pass, fw_num_fail, fw_num_skip;

static short log_handle = -1;
static char log_name[128];
static const char *suite_name = "?";

/* command line options (see fw_options) */
static int list_mode;               /* list cases instead of running */
static char case_filter[64];        /* run only this case, if set */
static int num_listed;              /* cases listed in list mode */

/* state of the current test case */
static int case_open;               /* a case is in progress */
static int case_failed;             /* at least one check failed */
static int case_resolved;           /* fail/skip already recorded */
static char case_id[32];

/* ---------------------------------------------------------------------- */
/* low level output                                                        */
/* ---------------------------------------------------------------------- */

void fw_print(const char *s)
{
    (void)Cconws(s);
}

static void log_raw(const char *s)
{
    if (log_handle >= 0)
        Fwrite(log_handle, strlen(s), s);
    fw_nf_stderr(s);                /* mirror to emulator console */
}

static void log_vfmt(const char *fmt, va_list ap)
{
    char buf[512];

    vsnprintf(buf, sizeof(buf) - 3, fmt, ap);
    strcat(buf, "\r\n");
    log_raw(buf);
}

void fw_logf(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    log_vfmt(fmt, ap);
    va_end(ap);
}

void fw_log_suspend(void)
{
    if (log_handle >= 0) {
        Fclose(log_handle);
        log_handle = -1;
    }
}

void fw_log_resume(void)
{
    long h = Fopen(log_name, 1);            /* write-only */
    if (h < 0)
        h = Fcreate(log_name, 0);
    if (h >= 0) {
        log_handle = (short)h;
        Fseek(0, log_handle, 2);            /* append */
    }
}

/* ---------------------------------------------------------------------- */
/* initialisation                                                          */
/* ---------------------------------------------------------------------- */

void fw_options(int argc, char *argv[])
{
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            fw_print("\r\nEmuTOS integration test suite\r\n"
                     "\r\n"
                     "usage: <program> [-l | --list] [-h | --help] "
                     "[CASE-ID]\r\n"
                     "\r\n"
                     "  -l, --list   list all test cases of this program "
                     "with their\r\n"
                     "               descriptions, without running any of "
                     "them\r\n"
                     "  -h, --help   show this help and exit\r\n"
                     "  CASE-ID      run only the named test case (as "
                     "printed by --list,\r\n"
                     "               e.g. dos-070)\r\n"
                     "\r\n"
                     "Without arguments all test cases are run (the "
                     "default).\r\n"
                     "Progress is shown on screen; detailed results are "
                     "appended to\r\n"
                     "TESTLOG.TXT in the current directory.\r\n");
            Pterm(0);
        } else if (strcmp(argv[i], "-l") == 0
                   || strcmp(argv[i], "--list") == 0) {
            list_mode = 1;
        } else if (argv[i][0] && argv[i][0] != '-') {
            strncpy(case_filter, argv[i], sizeof(case_filter) - 1);
            case_filter[sizeof(case_filter) - 1] = '\0';
        }
    }
}

void fw_init(const char *suite, const char *suite_desc, const char *logname)
{
    unsigned int d, t;
    char line[160];

    suite_name = suite;
    strcpy(log_name, logname ? logname : "TESTLOG.TXT");

    si_detect();
    fw_log_resume();

    fw_num_pass = fw_num_fail = fw_num_skip = 0;
    case_open = 0;
    num_listed = 0;

    d = (unsigned int)Tgetdate();
    t = (unsigned int)Tgettime();

    fw_logf("");
    fw_logf("==========================================================");
    if (list_mode) {
        fw_logf("SUITE %s: %s", suite, suite_desc);
        fw_logf("LIST MODE: the test cases below are listed, not run");
        snprintf(line, sizeof(line), "\r\n=== %s: available test cases ===\r\n",
                 suite);
        fw_print(line);
        return;
    }
    if (case_filter[0])
        fw_logf("CASE FILTER: only test case '%s' will be run",
                case_filter);
    fw_logf("SUITE %s: %s", suite, suite_desc);
    fw_logf("Date: %04u-%02u-%02u %02u:%02u:%02u (GEMDOS clock)",
            (d >> 9) + 1980, (d >> 5) & 0x0f, d & 0x1f,
            t >> 11, (t >> 5) & 0x3f, (t & 0x1f) * 2);

    /* machine identification, as required for the log file */
    if (fw_si.has_mch)
        fw_logf("Machine: %s (_MCH=0x%08lx)", si_machine_name(), fw_si.mch);
    else
        fw_logf("Machine: %s", si_machine_name());
    if (fw_si.has_cpu)
        fw_logf("CPU: _CPU cookie=%ld (680%02ld)", fw_si.cpu, fw_si.cpu);
    if (fw_si.has_vdo)
        fw_logf("Video: _VDO=0x%08lx", fw_si.vdo);
    if (fw_si.has_snd)
        fw_logf("Sound: _SND=0x%08lx", fw_si.snd);
    if (fw_si.has_fpu)
        fw_logf("FPU: _FPU=0x%08lx", fw_si.fpu);
    fw_logf("RAM: ST-RAM=%lu bytes (%lu KB), Alt-RAM=%lu bytes",
            fw_si.stram, fw_si.stram >> 10, fw_si.ttram);
    fw_logf("TOS: version 0x%04x, date 0x%08lx%s",
            fw_si.tos_version, fw_si.tos_date,
            fw_si.is_emutos ? ", EmuTOS ('ETOS' signature present)" : "");
    if (fw_si.emulated)
        fw_logf("Emulation: NatFeats present, emulator: %s",
                fw_si.emu_name[0] ? fw_si.emu_name : "(name not reported)");
    else
        fw_logf("Emulation: not detected "
                "(real hardware, or emulator without NatFeats)");
    fw_logf("Video mode: Getrez()=%d, %dx%d, %d plane(s), "
            "console font height=%d",
            fw_si.rez,
            fw_si.has_linea ? LA_UW(LA_V_REZ_HZ) : 0,
            fw_si.has_linea ? LA_UW(LA_V_REZ_VT) : 0,
            fw_si.has_linea ? LA_UW(LA_VPLANES) : 0,
            fw_si.font_h);
    fw_logf("----------------------------------------------------------");

    snprintf(line, sizeof(line), "\r\n=== %s: %s ===\r\n", suite, suite_desc);
    fw_print(line);
}

/* ---------------------------------------------------------------------- */
/* test cases                                                              */
/* ---------------------------------------------------------------------- */

int fw_case(const char *id, const char *desc)
{
    char line[96];

    if (case_open)
        fw_end();

    /* list mode: report the case (screen + log) without running it */
    if (list_mode) {
        fw_logf("CASE-LIST %s: %s", id, desc);
        snprintf(line, sizeof(line), "  %-12s %s\r\n", id, desc);
        fw_print(line);
        num_listed++;
        return 0;
    }

    /* a single case was selected: silently skip all others */
    if (case_filter[0] && strcmp(case_filter, id) != 0)
        return 0;

    case_open = 1;
    case_failed = 0;
    case_resolved = 0;
    strncpy(case_id, id, sizeof(case_id) - 1);
    case_id[sizeof(case_id) - 1] = '\0';

    fw_logf("CASE %s: %s", id, desc);

    snprintf(line, sizeof(line), "%s... ", id);
    fw_print(line);
    return 1;
}

int fw_chk(int cond, const char *what)
{
    if (!case_open)
        return cond;
    fw_logf("  check: %s -> %s", what, cond ? "ok" : "FAILED");
    if (!cond)
        case_failed = 1;
    return cond;
}

int fw_chk_l(int cond, const char *what, long observed)
{
    if (!case_open)
        return cond;
    fw_logf("  check: %s (observed %ld/0x%lx) -> %s",
            what, observed, observed, cond ? "ok" : "FAILED");
    if (!cond)
        case_failed = 1;
    return cond;
}

void fw_failf(const char *fmt, ...)
{
    va_list ap;
    char buf[256];

    if (!case_open)
        return;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    fw_logf("  failure: %s", buf);
    case_failed = 1;
}

void fw_skipf(const char *fmt, ...)
{
    va_list ap;
    char buf[256];

    if (!case_open)
        return;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    fw_logf("RESULT %s: SKIP (%s)", case_id, buf);
    fw_print("SKIP\r\n");
    fw_num_skip++;
    case_resolved = 1;
    case_open = 0;
}

void fw_end(void)
{
    if (!case_open || case_resolved)
        return;

    if (case_failed) {
        fw_logf("RESULT %s: FAIL", case_id);
        fw_print("FAIL\r\n");
        fw_num_fail++;
    } else {
        fw_logf("RESULT %s: PASS", case_id);
        fw_print("PASS\r\n");
        fw_num_pass++;
    }
    case_open = 0;
}

int fw_done(void)
{
    char line[128];

    if (case_open)
        fw_end();

    if (list_mode) {
        fw_logf("SUITE %s: %d test case(s) available",
                suite_name, num_listed);
        fw_log_suspend();
        snprintf(line, sizeof(line), "%s: %d test case(s) available\r\n",
                 suite_name, num_listed);
        fw_print(line);
        return 0;
    }

    if (case_filter[0]
        && fw_num_pass + fw_num_fail + fw_num_skip == 0)
        fw_logf("note: no test case named '%s' exists in suite %s",
                case_filter, suite_name);

    fw_logf("SUITE %s SUMMARY: total=%d pass=%d fail=%d skip=%d",
            suite_name,
            fw_num_pass + fw_num_fail + fw_num_skip,
            fw_num_pass, fw_num_fail, fw_num_skip);
    fw_log_suspend();

    snprintf(line, sizeof(line),
             "%s done: %d pass, %d fail, %d skip\r\n",
             suite_name, fw_num_pass, fw_num_fail, fw_num_skip);
    fw_print(line);

    return fw_num_fail;
}
