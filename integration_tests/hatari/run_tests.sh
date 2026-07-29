#!/bin/bash
#
# run_tests.sh - run the EmuTOS integration tests under Hatari
#
# This file is distributed under the GPL, version 2 or at your
# option any later version.  See doc/license.txt for details.
#
# Stages the test binaries into a GEMDOS hard disk directory, creates
# an EMUDESK.INF that auto-starts the master runner, boots Hatari and
# collects the results.  The log file (TESTLOG.TXT) and the completion
# marker (TESTDONE.TXT) are written into the staging directory, where
# they are directly readable by the host OS.
#
# The emulated machine type, CPU and memory size are selectable; by
# default the suite is executed twice (colour and monochrome monitor)
# so that the VT-52/VDI/AES tests cover both the 8 pixel and the
# 16 pixel system font.  With --all the whole supported matrix of
# (machine, CPU, RAM size) combinations is executed.
#
# This script is only used when running under Hatari; on real hardware
# the tests are started from the desktop without any scripting.
#
set -u

usage() {
    cat <<EOF
usage: $0 [options]

options:
  -m MACHINE   emulated machine: st, megast, ste, megaste, tt, falcon
               (default: st)
  -c CPU       CPU type: 000, 020, 030, 040, 060.
               st/megast/ste/megaste: 000 (default), 020, 030, 040, 060
               tt/falcon:             030 (default), 040, 060
  -r RAM       ST-RAM size in MB (1, 2, 4, ..., 14; default: 4)
  --ttram MB   TT-RAM (alternate RAM) size in MB (default: 8; use 0
               to disable).  Also usable on the ST family (like a
               real-world alternate RAM expansion).
  -t TOSIMAGE  EmuTOS ROM image (default: newest etos*.img in the
               repository root, or \$EMUTOS_ROM)
  -d DISPLAY   color, mono or both (default: both; color with --all).
               Each display type selects a different system font height
               (8 px in colour low/medium resolution, 16 px in
               monochrome/high), so 'both' gives full font coverage.
  --all        run ALL supported (machine, CPU, RAM) combinations:
               {st,megast,ste,megaste} x {000,020,030,040,060}
               and {tt,falcon} x {030,040,060}, each with 1, 4 and
               14 MB of ST-RAM.  -m/-c/-r are ignored.  Known broken
               combinations (see is_broken below) are skipped and
               reported.
  --list       list all available test cases of every suite without
               running any of them (boots the emulator once)
  --case ID    run only the named test case (e.g. dos-070); the
               default without --case is to run all test cases
  --hatari-tests
               run the Hatari-only test category: scenarios that need
               a specific emulator setup and therefore cannot run on
               real hardware unchanged:
                 hatari-xhdi-mbr    XHDI tests, booted from an ACSI
                                    hard disk image with a DOS MBR
                 hatari-xhdi-atari  XHDI tests, booted from an ACSI
                                    hard disk image with an Atari
                                    (AHDI) partition table
                 hatari-boot-mbr    boot test from an MBR ACSI image
                 hatari-boot-atari  boot test from an Atari ACSI image
                 hatari-xhdi-ide    XHDI tests, booted from an IDE
                                    hard disk image (Atari partition
                                    table)
                 hatari-boot-ide    boot test from an IDE image
                                    (Atari partition table)
               The 1 GB boot images are created on the fly with
               make_hd_image.sh (sparse files).
  -o OUTDIR    base directory for the staging/work directories
               (default: <script dir>/work)
  --clean      delete ALL previous test outputs (the whole OUTDIR,
               including old logs, staging directories and disk
               images) before doing anything else, giving a clean
               environment for this run
  -v VBLS      safety cap on emulated VBLs before Hatari gives up
               (default: 100000); normally the runner shuts the
               emulator down via NatFeats long before this
  --show       show the emulator window (default: headless)
  -h           this help

examples:
  $0 -m st -r 4                # Atari ST, 4 MB, colour + mono
  $0 -m ste -c 020 -r 4        # STe with a 68020 accelerator
  $0 -m falcon -c 060 -r 14    # Falcon with a 68060 (CT60-like)
  $0 -m tt --ttram 512         # TT with 512 MB of TT-RAM
  $0 --list                    # list all test cases
  $0 -m st --case vt52-050     # run one single test case
  $0 --clean --all             # fresh environment, whole test matrix
  $0 --all                     # the whole test matrix
EOF
    exit 1
}

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
TESTS_DIR="$(dirname "$SCRIPT_DIR")"
REPO_DIR="$(dirname "$TESTS_DIR")"

MACHINE=st
CPU=""                          # empty = machine default
RAM=4
TTRAM=""                        # empty = default (8 MB)
TOS="${EMUTOS_ROM:-}"
DISPLAY_MODE=""
OUTBASE="$SCRIPT_DIR/work"
VBLS=100000
HEADLESS=1
RUN_ALL=0
HATARI_TESTS=0
LIST_MODE=0
CASE_ID=""
CLEAN=0

while [ $# -gt 0 ]; do
    case "$1" in
        -m) MACHINE="$2"; shift 2 ;;
        -c) CPU="$2"; shift 2 ;;
        -r) RAM="$2"; shift 2 ;;
        --ttram) TTRAM="$2"; shift 2 ;;
        -t) TOS="$2"; shift 2 ;;
        -d) DISPLAY_MODE="$2"; shift 2 ;;
        --all|--runAll|--runall) RUN_ALL=1; shift ;;
        --hatari-tests) HATARI_TESTS=1; shift ;;
        --list) LIST_MODE=1; shift ;;
        --case) CASE_ID="$2"; shift 2 ;;
        --clean) CLEAN=1; shift ;;
        -o) OUTBASE="$2"; shift 2 ;;
        -v) VBLS="$2"; shift 2 ;;
        --show) HEADLESS=0; shift ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; usage ;;
    esac
done

# options that are forwarded to the test binaries inside the emulated
# machine (through TESTOPTS.TXT, read by RUNTESTS.PRG)
TESTOPTS=""
[ "$LIST_MODE" = 1 ] && TESTOPTS="-l"
[ -n "$CASE_ID" ] && TESTOPTS="$CASE_ID"

# default display: full font coverage for single runs, colour only for
# the (already large) --all matrix and for listing
if [ -z "$DISPLAY_MODE" ]; then
    if [ "$RUN_ALL" = 1 ] || [ "$LIST_MODE" = 1 ]; then
        DISPLAY_MODE=color
    else
        DISPLAY_MODE=both
    fi
fi

# ---------------------------------------------------------------------
# machine / CPU validation helpers
# ---------------------------------------------------------------------

check_machine() {
    case "$1" in
        st|megast|ste|megaste|tt|falcon) return 0 ;;
        *) echo "error: unsupported machine '$1'" >&2; return 1 ;;
    esac
}

# native CPU of a machine (used when -c is not given)
default_cpu() {
    case "$1" in
        tt|falcon) echo 030 ;;
        *)         echo 000 ;;
    esac
}

# CPUs supported per machine:
#   ST/MegaST/STe/MegaSTe: 68000 native, 020/030/040/060 accelerators
#   TT/Falcon: 68030 native, 040/060 accelerators (a 68000/68020
#              cannot address the TT/Falcon hardware properly, so
#              those are not offered)
check_cpu() {                   # $1 = machine, $2 = cpu
    case "$1" in
        tt|falcon)
            case "$2" in 030|040|060) return 0 ;; esac ;;
        *)
            case "$2" in 000|020|030|040|060) return 0 ;; esac ;;
    esac
    echo "error: CPU 68$2 is not supported for machine '$1'" >&2
    return 1
}

# map the 0x0 CPU name to the Hatari --cpulevel value ("680x0";
# note that there is no level 5, the 68060 is level 6)
cpu_level() {
    case "$1" in
        000) echo 0 ;;
        020) echo 2 ;;
        030) echo 3 ;;
        040) echo 4 ;;
        060) echo 6 ;;
    esac
}

# TT-RAM (alternate RAM) size; defaults to 8 MB on every machine type,
# including the ST family (emulating a real-world alternate RAM
# expansion), so the GEMDOS Mxalloc TT-RAM tests are exercised
ttram_for() {                   # $1 = machine
    echo "${TTRAM:-8}"
}

# ---------------------------------------------------------------------
# known broken (machine, CPU, RAM, monitor) combinations.
# These are HOST-side Hatari 2.3.1 emulation problems, not EmuTOS or
# test suite bugs; they are skipped and reported instead of crashing
# or hanging the whole matrix.  Prints the reason and returns 0 when
# the combination is broken.
# ---------------------------------------------------------------------
is_broken() {                   # $1=machine $2=cpu $3=ram $4=monitor
    case "$1-$2-$3-$4" in
        tt-*-*-mono)
            echo "Hatari 2.3.1 segfaults emulating the TT monochrome" \
                 "monitor (1280x960) with the dummy SDL video driver"
            return 0 ;;
    esac
    return 1
}

# ---------------------------------------------------------------------
# prerequisites
# ---------------------------------------------------------------------

check_machine "$MACHINE" || exit 1

# locate a TOS image if none was given.  Note: TT and Falcon need at
# least the 512k EmuTOS image; the 192k/256k images fall back to STe
# mode in Hatari.
if [ -z "$TOS" ]; then
    TOS=$(ls -t "$REPO_DIR"/etos1024k*.img "$REPO_DIR"/etos512*.img \
                "$REPO_DIR"/etos256*.img "$REPO_DIR"/etos192*.img \
                2>/dev/null | head -1)
fi
if [ -z "$TOS" ] || [ ! -f "$TOS" ]; then
    echo "error: no EmuTOS image found; build one (e.g. 'make 512' in" \
         "the repository root) or pass -t" >&2
    exit 1
fi

if ! command -v hatari >/dev/null; then
    cat >&2 <<'EOF'
error: the Hatari emulator ('hatari') was not found in PATH

This script runs the EmuTOS integration tests inside Hatari, a free
Atari ST/STE/TT/Falcon emulator (https://hatari.tuxfamily.org/).

How to install it:
  Debian/Ubuntu:  sudo apt-get install hatari
  Fedora/RHEL:    sudo dnf install hatari
                  (enable RPM Fusion if it is not in the base repos)
  Arch Linux:     sudo pacman -S hatari
  openSUSE:       sudo zypper install hatari
  macOS:          brew install hatari       (Homebrew, https://brew.sh)
                  or: sudo port install hatari   (MacPorts)

Alternatively build it from source:
  https://framagit.org/hatari/hatari
EOF
    exit 1
fi

# --clean: wipe all previous test outputs (staging directories, logs,
# disk images) so this run starts from a clean environment
if [ "$CLEAN" = 1 ]; then
    if [ -d "$OUTBASE" ]; then
        echo "cleaning previous test outputs: $OUTBASE"
        rm -rf "${OUTBASE:?}"
    else
        echo "nothing to clean ($OUTBASE does not exist)"
    fi
fi

# make sure the test binaries exist
if [ ! -f "$TESTS_DIR/build/RUNTESTS.PRG" ]; then
    echo "building the test binaries..."
    make -C "$TESTS_DIR" || exit 1
fi

case "$DISPLAY_MODE" in
    color|mono|both) ;;
    *) echo "error: -d must be color, mono or both" >&2; exit 1 ;;
esac

# the monitor type selects the boot resolution and thereby the system
# font height (8 or 16 px); the Falcon drives a VGA monitor instead of
# an Atari RGB monitor
monitors_for() {                # $1 = machine
    local list
    case "$DISPLAY_MODE" in
        color) list="rgb" ;;
        mono)  list="mono" ;;
        both)  list="rgb mono" ;;
    esac
    if [ "$1" = falcon ]; then
        list=${list/rgb/vga}
    fi
    echo "$list"
}

# ---------------------------------------------------------------------
# execute one (machine, cpu, ram, monitor) combination
# fills RUN_RESULT with a one-line summary; returns 0 on all-pass
# ---------------------------------------------------------------------
run_one() {                     # $1=machine $2=cpu $3=ram $4=monitor
    local M="$1" C="$2" R="$3" MON="$4"
    local WORK REASON FAILED LERR TTR

    TTR=$(ttram_for "$M")
    RUN_RESULT="$M cpu=68$C ram=${R}M ttram=${TTR}M $MON: "

    if REASON=$(is_broken "$M" "$C" "$R" "$MON"); then
        echo "=== SKIP: machine=$M cpu=68$C ram=${R}MB monitor=$MON"
        echo "    known broken combination: $REASON"
        RUN_RESULT+="SKIPPED (broken in Hatari: $REASON)"
        return 0
    fi

    WORK="$OUTBASE/$M-$C-$MON-${R}M"
    echo "=== run: machine=$M cpu=68$C ram=${R}MB monitor=$MON ==="
    echo "    workdir: $WORK"

    rm -rf "$WORK"
    mkdir -p "$WORK"
    cp "$TESTS_DIR"/build/*.TOS "$TESTS_DIR"/build/*.PRG "$WORK/"

    # auto-start the master runner from the GEMDOS hard disk (C:)
    printf '#Z 00 C:\\RUNTESTS.PRG@\r\n' > "$WORK/EMUDESK.INF"
    # tell the runner to power the emulator off when done (NatFeats)
    : > "$WORK/SHUTDOWN.FLG"
    # forward test options (case list / single case) to the runner
    if [ -n "$TESTOPTS" ]; then
        printf '%s\r\n' "$TESTOPTS" > "$WORK/TESTOPTS.TXT"
    fi

    local HATARI_OPTS=(
        --machine "$M"
        --cpulevel "$(cpu_level "$C")"
        --memsize "$R"
        --monitor "$MON"
        --tos "$TOS"
        --harddrive "$WORK"
        --natfeats on
        --fast-boot on
        --fast-forward on
        --sound off
        --run-vbls "$VBLS"
        --confirm-quit off
        --statusbar off
        --addr24 off
    )
    # 32-bit addressing is enabled by default for all tests (needed
    # for TT-RAM; harmless otherwise).  Note that Hatari keeps a
    # plain 68000/68010 on a 24-bit bus regardless, so TT-RAM is only
    # visible with a 68020 or better (-c 020/030/040/060) - exactly
    # as on real hardware.
    [ "$TTR" != 0 ] && HATARI_OPTS+=(--ttram "$TTR")
    [ "$M" = falcon ] && HATARI_OPTS+=(--dsp none)

    if [ "$HEADLESS" = 1 ]; then
        SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            hatari "${HATARI_OPTS[@]}" >/dev/null 2>&1
    else
        hatari "${HATARI_OPTS[@]}"
    fi

    if [ ! -f "$WORK/TESTDONE.TXT" ]; then
        echo "!!! run did not complete (no TESTDONE.TXT); check" \
             "$WORK/TESTLOG.TXT"
        RUN_RESULT+="DID NOT COMPLETE"
        return 1
    fi

    # in list mode just show the collected case list
    if [ "$LIST_MODE" = 1 ]; then
        echo "    available test cases:"
        sed -n 's/^CASE-LIST /      /p' "$WORK/TESTLOG.TXT"
        RUN_RESULT+="listed"
        return 0
    fi

    FAILED=$(sed -n 's/^FAILED=\([0-9]*\).*/\1/p' "$WORK/TESTDONE.TXT")
    LERR=$(sed -n 's/^LAUNCH_ERRORS=\([0-9]*\).*/\1/p' "$WORK/TESTDONE.TXT")
    echo "    result: $FAILED failed case(s), $LERR launch error(s)"
    echo "    summary from the log:"
    grep 'SUITE .* SUMMARY' "$WORK/TESTLOG.TXT" | sed 's/^/      /'
    echo "    full log: $WORK/TESTLOG.TXT"

    RUN_RESULT+="$FAILED failed, $LERR launch errors"
    if [ "${FAILED:-1}" != 0 ] || [ "${LERR:-1}" != 0 ]; then
        return 1
    fi
    return 0
}

# ---------------------------------------------------------------------
# Hatari-only test scenarios: boot EmuTOS from a partitioned hard disk
# image (created with make_hd_image.sh) attached as ACSI drive 0.
# These depend on a specific emulator setup and are therefore not part
# of the normal suites that also run on real hardware.
#
# run_hatari_scenario <name> <parttype> <mode> <bus>
#   parttype: mbr | atari      (partition table of the boot image)
#   mode:     xhdi | boot      (run the XHDI suite from the desktop,
#                               or only verify booting via AUTO)
#   bus:      acsi | ide       (how the image is attached to Hatari)
# ---------------------------------------------------------------------
FATOFS=$((2048 * 512))          # byte offset of the FAT partition

run_hatari_scenario() {         # $1=name $2=parttype $3=mode $4=bus
    local NAME="$1" PART="$2" MODE="$3" BUS="$4"
    local WORK="$OUTBASE/$NAME" IMG FAILED LERR

    RUN_RESULT="$NAME: "
    echo "=== hatari-only scenario: $NAME (partition table: $PART," \
         "mode: $MODE, bus: $BUS) ==="
    rm -rf "$WORK"
    mkdir -p "$WORK"
    IMG="$WORK/boot.img"

    # SETUP: create the 1 GB boot image and populate its FAT partition
    "$SCRIPT_DIR/make_hd_image.sh" -o "$IMG" -t "$PART" -s 1024 || {
        RUN_RESULT+="IMAGE CREATION FAILED"; return 1; }

    local MTOOLS="mcopy -i $IMG@@$FATOFS"
    if ! command -v mcopy >/dev/null; then
        echo "error: mtools (mcopy) needed to populate the image" >&2
        RUN_RESULT+="MTOOLS MISSING"; return 1
    fi

    if [ "$MODE" = boot ]; then
        # boot verification only: BOOTCHK.PRG in the AUTO folder
        mmd -i "$IMG@@$FATOFS" ::/AUTO
        $MTOOLS "$TESTS_DIR/build/BOOTCHK.PRG" ::/AUTO/BOOTCHK.PRG
        touch "$WORK/SHUTDOWN.FLG"
        $MTOOLS "$WORK/SHUTDOWN.FLG" ::/SHUTDOWN.FLG
    else
        # XHDI tests: auto-start the runner with the XHDI suite filter
        $MTOOLS "$TESTS_DIR"/build/*.TOS "$TESTS_DIR"/build/*.PRG ::/
        printf '#Z 00 C:\\RUNTESTS.PRG@\r\n' > "$WORK/EMUDESK.INF"
        printf -- '-s XHDI\r\n' > "$WORK/TESTOPTS.TXT"
        touch "$WORK/SHUTDOWN.FLG"
        $MTOOLS "$WORK/EMUDESK.INF" ::/EMUDESK.INF
        $MTOOLS "$WORK/TESTOPTS.TXT" ::/TESTOPTS.TXT
        $MTOOLS "$WORK/SHUTDOWN.FLG" ::/SHUTDOWN.FLG
    fi

    # run EmuTOS with the image as the (only) boot device.
    # NOTE: --fast-boot must stay OFF here: Hatari's fast-boot TOS
    # patch forces the boot device to A:, which would bypass booting
    # from the hard disk image (--fast-forward keeps the run quick).
    local HATARI_OPTS=(
        --machine st
        --memsize 4
        --monitor rgb
        --tos "$TOS"
        --natfeats on
        --fast-boot off
        --fast-forward on
        --sound off
        --run-vbls "$VBLS"
        --confirm-quit off
        --statusbar off
    )
    if [ "$BUS" = ide ]; then
        # the image content is bus-independent; '--ide-swap 0=auto'
        # makes Hatari pick the right IDE byte order for a raw image
        HATARI_OPTS+=(--ide-master "$IMG" --ide-swap 0=auto)
    else
        HATARI_OPTS+=(--acsi "0=$IMG")
    fi
    if [ "$HEADLESS" = 1 ]; then
        SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            hatari "${HATARI_OPTS[@]}" >/dev/null 2>&1
    else
        hatari "${HATARI_OPTS[@]}"
    fi

    # collect the results from inside the image
    $MTOOLS ::/TESTDONE.TXT "$WORK/TESTDONE.TXT" 2>/dev/null || true
    $MTOOLS ::/TESTLOG.TXT "$WORK/TESTLOG.TXT" 2>/dev/null || true

    if [ ! -f "$WORK/TESTDONE.TXT" ]; then
        echo "!!! scenario did not complete (no TESTDONE.TXT inside" \
             "the image); EmuTOS probably failed to boot from the" \
             "$PART image"
        RUN_RESULT+="DID NOT COMPLETE (boot failure?)"
        return 1
    fi

    FAILED=$(sed -n 's/^FAILED=\([0-9]*\).*/\1/p' "$WORK/TESTDONE.TXT")
    LERR=$(sed -n 's/^LAUNCH_ERRORS=\([0-9]*\).*/\1/p' "$WORK/TESTDONE.TXT")
    echo "    result: $FAILED failed case(s), $LERR launch error(s)"
    echo "    summary from the log:"
    grep 'SUITE .* SUMMARY' "$WORK/TESTLOG.TXT" 2>/dev/null | sed 's/^/      /'
    echo "    full log: $WORK/TESTLOG.TXT (extracted from the image)"

    RUN_RESULT+="$FAILED failed, $LERR launch errors"
    if [ "${FAILED:-1}" != 0 ] || [ "${LERR:-1}" != 0 ]; then
        return 1
    fi
    return 0
}

# ---------------------------------------------------------------------
# main
# ---------------------------------------------------------------------

overall_rc=0
SUMMARY=()

if [ "$HATARI_TESTS" = 1 ]; then
    for SCEN in "hatari-xhdi-mbr mbr xhdi acsi" \
                "hatari-xhdi-atari atari xhdi acsi" \
                "hatari-boot-mbr mbr boot acsi" \
                "hatari-boot-atari atari boot acsi" \
                "hatari-xhdi-ide atari xhdi ide" \
                "hatari-boot-ide atari boot ide"; do
        set -- $SCEN
        if run_hatari_scenario "$1" "$2" "$3" "$4"; then
            SUMMARY+=("OK   $RUN_RESULT")
        else
            SUMMARY+=("FAIL $RUN_RESULT")
            overall_rc=1
        fi
    done
    echo
    echo "=========== hatari-only test summary ==========="
    printf '%s\n' "${SUMMARY[@]}"
    echo "================================================"
elif [ "$RUN_ALL" = 1 ]; then
    for M in st megast ste megaste tt falcon; do
        case "$M" in
            tt|falcon) CPUS="030 040 060" ;;
            *)         CPUS="000 020 030 040 060" ;;
        esac
        for C in $CPUS; do
            for R in 1 4 14; do
                for MON in $(monitors_for "$M"); do
                    if run_one "$M" "$C" "$R" "$MON"; then
                        SUMMARY+=("OK   $RUN_RESULT")
                    else
                        SUMMARY+=("FAIL $RUN_RESULT")
                        overall_rc=1
                    fi
                done
            done
        done
    done
    echo
    echo "================ matrix summary ================"
    printf '%s\n' "${SUMMARY[@]}"
    echo "================================================"
else
    [ -z "$CPU" ] && CPU=$(default_cpu "$MACHINE")
    check_cpu "$MACHINE" "$CPU" || exit 1
    for MON in $(monitors_for "$MACHINE"); do
        run_one "$MACHINE" "$CPU" "$RAM" "$MON" || overall_rc=1
    done
fi

exit $overall_rc
