/*
 * runtests.c - master test runner
 *
 * Launches every test suite in sequence with Pexec() and aggregates
 * the results (each suite returns its number of failed test cases via
 * Pterm).  This makes it possible to run the whole collection on real
 * hardware without any scripting: just double-click RUNTESTS.PRG in
 * the desktop.
 *
 * Under Hatari the runner is auto-started through EMUDESK.INF; when a
 * file named SHUTDOWN.FLG exists in the current directory and the
 * NatFeats interface is available, the runner powers the emulator off
 * after writing the results, so that the host script can collect
 * TESTDONE.TXT and TESTLOG.TXT.  (The flag file is used instead of a
 * command line because no scripting exists on the TOS side.)
 *
 * Test case selection: the runner forwards its command line to every
 * suite, so 'RUNTESTS.PRG -l' lists all test cases of all suites and
 * 'RUNTESTS.PRG dos-070' runs only that single test case (suites that
 * do not contain it run zero cases).  Because the EMUDESK.INF
 * auto-start mechanism cannot pass a command line, the runner also
 * reads the options from an optional file TESTOPTS.TXT (first line)
 * in the current directory; the Hatari script creates that file.
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include <osbind.h>
#include <stdio.h>
#include <string.h>
#include "testfw.h"

static const char *const suites[] = {
    "T_BIOS.TOS",
    "T_XBIOS.TOS",
    "T_GEMDOS.TOS",
    "T_LINEA.TOS",
    "T_VT52.TOS",
    "T_XHDI.TOS",
    "T_VDI.PRG",
    "T_AES.PRG",
};
#define NUM_SUITES (int)(sizeof(suites) / sizeof(suites[0]))

/* Pexec command line for the children: length byte + text */
static char child_cmdline[126];

/* '-s NAME' runner option: only launch suites whose file name
 * contains NAME (e.g. '-s XHDI'); empty = all suites */
static char suite_filter[16];

/* case-insensitive substring search (8-bit clean is not needed for
 * the ASCII suite names) */
static int name_matches(const char *name, const char *pat)
{
    size_t nl = strlen(name), pl = strlen(pat), i, j;

    if (!pl)
        return 1;
    for (i = 0; i + pl <= nl; i++) {
        for (j = 0; j < pl; j++) {
            char a = name[i + j], b = pat[j];
            if (a >= 'a' && a <= 'z') a -= 32;
            if (b >= 'a' && b <= 'z') b -= 32;
            if (a != b)
                break;
        }
        if (j == pl)
            return 1;
    }
    return 0;
}

/* build the child command line from our own argv, or - when started
 * without arguments (EMUDESK.INF auto-start) - from the first line of
 * the optional TESTOPTS.TXT file.  The runner-only '-s NAME' option
 * is consumed here and NOT forwarded to the children. */
static void build_child_cmdline(int argc, char *argv[])
{
    char opts[120];
    char fileopts[120];
    int i;

    opts[0] = '\0';
    suite_filter[0] = '\0';

    /* collect the raw option words (argv, or TESTOPTS.TXT line) */
    if (argc > 1) {
        for (i = 1; i < argc; i++) {
            if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
                strncpy(suite_filter, argv[++i],
                        sizeof(suite_filter) - 1);
                continue;
            }
            if (opts[0])
                strncat(opts, " ", sizeof(opts) - strlen(opts) - 1);
            strncat(opts, argv[i], sizeof(opts) - strlen(opts) - 1);
        }
    } else {
        long h = Fopen("TESTOPTS.TXT", 0);
        if (h >= 0) {
            long n = Fread((short)h, sizeof(fileopts) - 1, fileopts);
            char *tok;
            Fclose((short)h);
            if (n < 0)
                n = 0;
            fileopts[n] = '\0';
            /* keep only the first line, strip CR/LF */
            fileopts[strcspn(fileopts, "\r\n")] = '\0';
            /* tokenize; consume '-s NAME', forward the rest */
            for (tok = strtok(fileopts, " "); tok;
                 tok = strtok(NULL, " ")) {
                if (strcmp(tok, "-s") == 0) {
                    tok = strtok(NULL, " ");
                    if (tok)
                        strncpy(suite_filter, tok,
                                sizeof(suite_filter) - 1);
                    continue;
                }
                if (opts[0])
                    strncat(opts, " ", sizeof(opts) - strlen(opts) - 1);
                strncat(opts, tok, sizeof(opts) - strlen(opts) - 1);
            }
        }
    }

    child_cmdline[0] = (char)strlen(opts);
    strcpy(child_cmdline + 1, opts);
}

int main(int argc, char *argv[])
{
    long total_fail = 0, launch_errors = 0;
    long results[NUM_SUITES];
    int i;
    char line[128];

    build_child_cmdline(argc, argv);
    fw_options(argc, argv);
    fw_init("RUNNER", "master test runner (launches all suites)", NULL);
    if (child_cmdline[0])
        fw_logf("RUNNER: forwarding options '%s' to all suites",
                child_cmdline + 1);
    if (suite_filter[0])
        fw_logf("RUNNER: suite filter '-s %s': only matching suites "
                "will be launched", suite_filter);

    for (i = 0; i < NUM_SUITES; i++) {
        long r;

        if (!name_matches(suites[i], suite_filter)) {
            fw_logf("RUNNER: skipping %s (suite filter)", suites[i]);
            results[i] = 0;
            continue;
        }

        fw_logf("RUNNER: launching %s", suites[i]);
        /* the log file must be closed while the child appends to it */
        fw_log_suspend();
        r = Pexec(0, suites[i], child_cmdline, NULL);
        fw_log_resume();

        results[i] = r;
        if (r < 0) {
            fw_logf("RUNNER: could not start %s (GEMDOS error %ld)",
                    suites[i], r);
            snprintf(line, sizeof(line), "%s: LAUNCH ERROR %ld\r\n",
                     suites[i], r);
            fw_print(line);
            launch_errors++;
        } else {
            fw_logf("RUNNER: %s finished with %ld failed case(s)",
                    suites[i], r);
            total_fail += r;
        }
    }

    fw_logf("RUNNER: all suites finished: %ld failed case(s), "
            "%ld launch error(s)", total_fail, launch_errors);
    for (i = 0; i < NUM_SUITES; i++)
        fw_logf("RUNNER:   %-12s -> %ld", suites[i], results[i]);

    /* write the machine-readable completion marker for the host */
    {
        long h = Fcreate("TESTDONE.TXT", 0);
        if (h >= 0) {
            char buf[80];
            snprintf(buf, sizeof(buf), "FAILED=%ld\r\nLAUNCH_ERRORS=%ld\r\n",
                     total_fail, launch_errors);
            Fwrite((short)h, strlen(buf), buf);
            Fclose((short)h);
        }
    }

    snprintf(line, sizeof(line),
             "\r\nALL SUITES DONE: %ld failed, %ld launch errors\r\n",
             total_fail, launch_errors);
    fw_print(line);

    /* under an emulator with NatFeats: power off if requested by the
     * host script (flag file present) */
    {
        long h = Fopen("SHUTDOWN.FLG", 0);
        if (h >= 0) {
            Fclose((short)h);
            if (fw_nf_present()) {
                fw_logf("RUNNER: SHUTDOWN.FLG present, shutting the "
                        "emulator down");
                fw_done();
                fw_nf_shutdown();
            } else {
                fw_logf("RUNNER: SHUTDOWN.FLG present but no NatFeats; "
                        "leaving the machine running");
            }
        }
    }

    fw_done();
    Pterm((int)(total_fail + launch_errors));
    return 0;                           /* not reached */
}
