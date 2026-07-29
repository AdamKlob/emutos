EmuTOS integration tests
========================

This directory contains an integration test suite for the operating
system.  The tests exercise the public programming interfaces of a
running TOS from the point of view of an application: VT-52 console,
BIOS, XBIOS, GEMDOS, Line-A, VDI, AES and XHDI.

The tests run on original hardware (Atari ST, STe, Mega STe, TT and
Falcon, with or without a 68020/030/040/060 CPU accelerator, and,
with the ColdFire build, on the FireBee) as well as under the Hatari
emulator.  They are written in C with a small amount of m68k
assembler (only where unavoidable: NatFeats opcodes and the guarded
Line-A initialisation).  On the FireBee the assembler module is
compiled out entirely (C stubs report NatFeats/Line-A as unavailable
and the depending cases are skipped with a documented reason), so no
68k-only code ever runs there.

Layout
------

  common/           test framework
    testfw.h/.c     case bookkeeping, screen progress, log file
    sysinfo.c       machine/memory/emulator/TOS detection
    natfeat.S       NatFeats detection + safe Line-A init (assembler)
  tests/
    t_bios.c        BIOS (trap #13) tests           -> T_BIOS.TOS
    t_xbios.c       XBIOS (trap #14) tests          -> T_XBIOS.TOS
    t_gemdos.c      GEMDOS (trap #1) tests          -> T_GEMDOS.TOS
    t_linea.c       Line-A tests                    -> T_LINEA.TOS
    t_vt52.c        VT-52 console tests             -> T_VT52.TOS
    t_xhdi.c        XHDI driver interface tests     -> T_XHDI.TOS
    t_vdi.c         VDI tests (GEM application)     -> T_VDI.PRG
    t_aes.c         AES tests (GEM application)     -> T_AES.PRG
    runtests.c      master runner                   -> RUNTESTS.PRG
    bootchk.c       AUTO-folder boot verification   -> BOOTCHK.PRG
  hatari/
    run_tests.sh    host-side runner script for Hatari
    make_hd_image.sh  creates bootable hard disk images (MBR/Atari)
  Makefile          builds everything into build/

The suite is split into one binary per subsystem so that each program
stays small; everything runs comfortably in 4 MB of RAM (each binary
is a few tens of KB and allocates at most a 16 KB I/O buffer plus a
1 KB raster buffer at runtime).

Building
--------

A m68k-atari-mint cross toolchain (GCC, MiNTLib, GEMlib) is required,
e.g. Vincent Riviere's Debian/Ubuntu packages.

    make            build 68000 binaries into build/ (these run on
                    all machines from the ST to the Falcon, on any
                    68000/020/030/040/060 CPU, and on all emulators)
    make firebee    additionally build ColdFire V4e binaries into
                    build-firebee/ for EmuTOS on the FireBee
    make clean      remove the build products

Running on real hardware
------------------------

Copy the contents of build/ (build-firebee/ for the FireBee) onto a
disk and start RUNTESTS.PRG from the desktop; it launches all suites
in sequence.  Individual suites can also be started directly
(T_BIOS.TOS, T_VDI.PRG, ...).  No scripting is used or needed on the
TOS side.

Listing and selecting test cases: every test binary (and the runner,
which forwards its command line to all suites) understands

    -l, --list   list all test cases with their descriptions,
                 without running any of them
    -h, --help   print a usage summary explaining these parameters
                 and exit
    <case-id>    run only the named test case (e.g. dos-070);
                 without arguments all test cases are run (default)

Progress is shown on the screen; detailed results are appended to
TESTLOG.TXT in the current directory.  A machine-readable completion
marker is written to TESTDONE.TXT by the runner.

Font height coverage (VT-52, VDI, AES): the VDI suite tests the 8 and
the 16 pixel font in a single run (vst_height).  The VT-52 console
and the AES use the system font selected by the boot resolution
(8 pixels in ST low/medium, 16 pixels in monochrome/high resolutions),
which an application cannot switch safely on arbitrary monitors, so
run the suite once in a low/medium resolution and once in a
high/monochrome resolution; the case for the inactive font height is
reported as SKIP with the reason in the log.

Machine-specific test cases (e.g. TT shifter, Falcon Videl, PSG) are
automatically skipped, with the reason documented in the log, when the
hardware is not present.

XHDI: the T_XHDI.TOS suite detects at run time whether an XHDI driver
is installed (the 'XHDI' cookie with its 0x27011992 magic) and skips
all its cases, with the reason documented in the log, when it is not.
Cases that need an XHDI-managed hard disk (device inquiry, capacity,
sector read) additionally skip when only floppy/GEMDOS-HD drives
exist; boot from a real hard disk (or a Hatari disk image, see below)
to run them.  XHDI calls use the word-packed XHDI stack layout
(assembler shim in common/natfeat.S) and run in supervisor mode, as
the XHDI specification requires.

Running under Hatari
--------------------

    hatari/run_tests.sh [-m machine] [-c cpu] [-r ram_mb] [-t tos.img]
                        [-d color|mono|both] [--ttram mb] [--all]
                        [--list] [--case ID] [--clean] [--show]

The script verifies that Hatari is installed and prints installation
instructions for common Linux distributions and macOS when it is not.
--clean deletes all previous test outputs (staging directories, logs
and disk images under hatari/work/) before running, giving a clean
environment.

The emulated CPU is selectable with -c:

    st/megast/ste/megaste:  000 (default), 020, 030, 040, 060
    tt/falcon:              030 (default), 040, 060

(a 68000/68020 cannot drive the TT/Falcon hardware, so those
combinations are not offered).

Examples:

    hatari/run_tests.sh -m st -r 4          # ST, 4 MB, both monitors
    hatari/run_tests.sh -m ste -c 020 -r 4  # STe with a 68020
    hatari/run_tests.sh -m tt -r 8 --ttram 512
    hatari/run_tests.sh -m falcon -c 060 -r 14   # CT60-like Falcon
    hatari/run_tests.sh --list              # list all test cases
    hatari/run_tests.sh -m st --case vt52-050    # single test case
    hatari/run_tests.sh --all               # the whole matrix

TT-RAM: every emulated machine gets 8 MB of TT-RAM (alternate RAM) by
default, configurable with --ttram (0 disables it), and 32-bit
addressing (--addr24 off) is enabled by default for all test runs.
This includes the ST family, emulating a real-world alternate RAM
expansion, so the GEMDOS Mxalloc TT-RAM test cases are exercised on
all machine types.  Note that alternate RAM lives above the 16 MB
mark and therefore needs a 32-bit CPU: Hatari keeps a plain 68000/
68010 on a 24-bit bus regardless of the addressing option (verified),
so combine --ttram with a 68020/030/040/060 CPU (e.g. '-m st -c 030')
to test it on the ST family, exactly as on real hardware.  When no
TT-RAM is visible, the TT-RAM test case detects this and is skipped
with the reason documented in the log.

--list and --case are forwarded to the test binaries inside the
emulated machine through a TESTOPTS.TXT file in the staging directory
(the EMUDESK.INF auto-start mechanism cannot pass command lines).
Without --case, all test cases are run (the default).

--all runs every supported (machine, CPU, RAM) combination:
{st,megast,ste,megaste} x {68000,020,030,040,060} and {tt,falcon} x
{68030,040,060}, each with 1, 4 and 14 MB of ST-RAM, and prints a
matrix summary at the end.  Known broken combinations are skipped
automatically and reported (see below).

The script stages the binaries into a GEMDOS hard-disk directory,
auto-starts RUNTESTS.PRG through EMUDESK.INF, and enables the Hatari
NatFeats interface so that the runner can power the emulator off when
finished.  TESTLOG.TXT and TESTDONE.TXT appear in the staging
directory (hatari/work/<machine>-<cpu>-<monitor>-<ram>M/) and are
directly readable by the host OS.  The default '-d both' executes the
suite once with a colour and once with a monochrome monitor to cover
both system font heights (--all defaults to colour to keep the matrix
size manageable).  The script exits with 0 iff no test case failed.

Known broken combinations (skipped by the script, kept in the
is_broken() table in run_tests.sh):

  - TT with a monochrome monitor (any CPU, any RAM size): Hatari
    2.3.1 crashes (host-side segfault) emulating the 1280x960 TT high
    mode with the dummy SDL video driver.  Use '-m tt -d color'
    (TT medium, 8 pixel font) and cover the 16 pixel font with an
    ST/STe/Falcon monochrome run instead.

Hatari cannot emulate the FireBee; the ColdFire binaries built with
'make firebee' are for real hardware only.

Hatari-only tests
-----------------

    hatari/run_tests.sh --hatari-tests

A separate category of tests that depend on a specific emulator setup
and therefore only run under Hatari (they are not part of the normal
suites, which run unchanged on real hardware).  Six scenarios are
executed, each booting EmuTOS from a partitioned 1 GB hard disk
image:

  hatari-xhdi-mbr     the XHDI suite (T_XHDI.TOS) with an ACSI image
                      as boot device, DOS MBR partition table
  hatari-xhdi-atari   the XHDI suite with an ACSI image as boot
                      device, Atari (AHDI) partition table
  hatari-boot-mbr     simple boot test: verifies EmuTOS boots from
                      the MBR ACSI image (BOOTCHK.PRG in the AUTO
                      folder checks the boot device and that the boot
                      partition is readable and writable)
  hatari-boot-atari   the same boot test with an Atari partition
                      table
  hatari-xhdi-ide     the XHDI suite with the Atari-partitioned image
                      attached as IDE master ('--ide-swap 0=auto'
                      selects the byte order for the raw image)
  hatari-boot-ide     the boot test from the IDE image

The images are created on the fly with make_hd_image.sh and populated
with mtools (mcopy); results (TESTLOG.TXT, TESTDONE.TXT) are written
by the guest onto the boot partition and extracted from the image
afterwards into hatari/work/hatari-*/.

Creating hard disk images manually:

    hatari/make_hd_image.sh -o disk.img [-t mbr|atari] [-s size_mb]

creates a sparse image (default 1 GB) with the selected partition
table type and a single FAT16 partition (32 KB clusters, within the
TOS limit of 65524 clusters), mounted by EmuTOS as drive C:.  The
same image works on every Hatari disk bus (--acsi, --scsi, or
--ide-master together with '--ide-swap 0=auto').  The script checks
for its host-side tool dependencies (mkfs.fat, sfdisk, python3,
truncate) and prints per-distribution/macOS installation instructions
when one is missing.

What is logged
--------------

Every run starts with a header block identifying the device under
test, as detected at run time:

  - machine type (cookie jar _MCH, plus _CPU/_VDO/_SND/_FPU),
  - ST-RAM and Alt-RAM size (phystop / ramtop system variables),
  - TOS version and vendor (EmuTOS is detected via its 'ETOS'
    OS-header signature),
  - whether an emulator was detected (NatFeats interface) and its
    name/version (NF_NAME); on real hardware, or in an emulator with
    NatFeats disabled, this is logged as "not detected",
  - the video mode and active console font height.

Every test case is logged with its identifier, a description of what
it tests, each individual check with the observed value, and a final
RESULT line (PASS/FAIL/SKIP with the skip reason).

Resource discipline
-------------------

  - RAM: every binary runs in well under 4 MB.
  - Storage: the GEMDOS suite creates at most ~1 MB of temporary files
    below ITSTTMP\ in the current directory (1 GB budget); each test
    case deletes its files (teardown), a final case verifies that the
    directory is empty and removes it.  Only the log files remain.
  - Screen/system state: every case that changes state (palette,
    keyboard rate, exception vectors, cursor, mouse, windows, ...)
    saves it in its setup and restores it in its teardown; setup and
    teardown code is marked with SETUP:/TEARDOWN: comments in the
    sources.

API reference: https://freemint.github.io/tos.hyp/en/index.html

Licence
-------

All files in this directory are distributed under the GNU General
Public License, version 2 or (at your option) any later version, the
same licence as EmuTOS itself; see doc/license.txt in the repository
root.  The NatFeats detection technique in common/natfeat.S is
derived from EmuTOS bios/natfeat.S (GPL v2+).  The test binaries link
against MiNTLib and GEMlib (LGPL), which is compatible with GPL v2
distribution; Hatari (GPL v2+) is only invoked as a separate program.
