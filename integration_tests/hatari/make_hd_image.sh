#!/bin/bash
#
# make_hd_image.sh - create a bootable Atari hard disk image
#
# This file is distributed under the GPL, version 2 or at your
# option any later version.  See doc/license.txt for details.
#
# Creates a hard disk image (default 1 GB, sparse) containing a
# partition table - either a DOS MBR or an Atari (AHDI) root sector,
# selectable with -t - and a single FAT16 filesystem partition
# spanning the rest of the disk.  The result is directly usable as a
# Hatari ACSI/SCSI disk image and is mounted as drive C: by EmuTOS.
#
# Layout (both variants):
#   sector 0            partition table (MBR or Atari root sector)
#   sectors 1..2047     unused (alignment)
#   sectors 2048..end   FAT16 partition (32 KB clusters, i.e. at most
#                       ~32700 clusters for 1 GB - within the TOS
#                       FAT16 limit of 65524 clusters)
#
# The Atari root sector format follows bios/atari_rootsec.h: entries
# of {flag, "BGM", start, size} (big-endian) at offset 0x1C6, disk
# size at 0x1C2.  The MBR uses partition type 0x06 (FAT16), which
# EmuTOS mounts natively.
#
set -eu

usage() {
    cat <<EOF
usage: $0 -o IMAGE [-t mbr|atari] [-s SIZE_MB]

  -o IMAGE     output image file (created sparse, overwritten)
  -t TYPE      partition table type: 'mbr' (DOS master boot record)
               or 'atari' (AHDI root sector).  Default: mbr
  -s SIZE_MB   total image size in MB (default: 1024 = 1 GB)
  -h           this help

The image contains a single FAT16 partition starting at sector 2048.
The same image works on every Hatari disk bus: attach it with
--acsi 0=IMAGE, --scsi 0=IMAGE, or --ide-master IMAGE (for IDE use
'--ide-swap 0=auto' so Hatari picks the right byte order).
EOF
    exit 1
}

# print installation instructions for a missing tool and exit
missing_tool() {                # $1 = tool, $2 = package hints
    cat >&2 <<EOF
error: required tool '$1' not found in PATH

How to install it:
$2
EOF
    exit 1
}

check_tools() {
    command -v mkfs.fat >/dev/null || missing_tool "mkfs.fat" \
"  Debian/Ubuntu:  sudo apt-get install dosfstools
  Fedora/RHEL:    sudo dnf install dosfstools
  Arch Linux:     sudo pacman -S dosfstools
  openSUSE:       sudo zypper install dosfstools
  macOS:          brew install dosfstools
                  (Homebrew, https://brew.sh)"

    # mkfs.fat must understand --offset (dosfstools >= 4.2)
    if ! mkfs.fat --help 2>&1 | grep -q -- --offset; then
        echo "error: mkfs.fat is too old (dosfstools >= 4.2 with" \
             "--offset support is required)" >&2
        exit 1
    fi

    if [ "$TYPE" = mbr ]; then
        command -v sfdisk >/dev/null || missing_tool "sfdisk" \
"  Debian/Ubuntu:  sudo apt-get install fdisk   (or: util-linux)
  Fedora/RHEL:    sudo dnf install util-linux
  Arch Linux:     sudo pacman -S util-linux
  openSUSE:       sudo zypper install util-linux
  macOS:          brew install util-linux
                  (installs to \$(brew --prefix)/opt/util-linux/sbin,
                  add that directory to your PATH)"
    fi

    command -v python3 >/dev/null || missing_tool "python3" \
"  Debian/Ubuntu:  sudo apt-get install python3
  Fedora/RHEL:    sudo dnf install python3
  Arch Linux:     sudo pacman -S python
  openSUSE:       sudo zypper install python3
  macOS:          brew install python3 (or use the Xcode CLT one)"

    command -v truncate >/dev/null || missing_tool "truncate" \
"  Debian/Ubuntu:  sudo apt-get install coreutils
  Fedora/RHEL:    sudo dnf install coreutils
  Arch Linux:     sudo pacman -S coreutils
  openSUSE:       sudo zypper install coreutils
  macOS:          brew install coreutils
                  (installed as 'gtruncate'; either add the gnubin
                  directory to your PATH or create a 'truncate' alias)"
}

IMAGE=""
TYPE=mbr
SIZE_MB=1024

while [ $# -gt 0 ]; do
    case "$1" in
        -o) IMAGE="$2"; shift 2 ;;
        -t) TYPE="$2"; shift 2 ;;
        -s) SIZE_MB="$2"; shift 2 ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; usage ;;
    esac
done

[ -n "$IMAGE" ] || usage
case "$TYPE" in mbr|atari) ;; *) echo "error: -t must be mbr or atari" >&2; exit 1 ;; esac

PSTART=2048                             # partition start sector
TOTAL_SECTORS=$((SIZE_MB * 2048))       # 512-byte sectors
PSIZE=$((TOTAL_SECTORS - PSTART))       # partition size in sectors

check_tools

# create the sparse image
rm -f "$IMAGE"
truncate -s "${SIZE_MB}M" "$IMAGE"

if [ "$TYPE" = mbr ]; then
    # DOS MBR with one FAT16 partition (type 0x06)
    sfdisk --quiet --no-tell-kernel "$IMAGE" >/dev/null <<EOF
label: dos
start=$PSTART, size=$PSIZE, type=06, bootable
EOF
else
    # Atari (AHDI) root sector, layout per EmuTOS bios/atari_rootsec.h:
    #   0x1C2 hd_siz    disk size in sectors        (big-endian ULONG)
    #   0x1C6 part[0]   flg=0x01 (exists), id="BGM",
    #                   st, siz                     (big-endian ULONGs)
    python3 - "$IMAGE" "$TOTAL_SECTORS" "$PSTART" "$PSIZE" <<'PYEOF'
import struct, sys
image, total, start, size = sys.argv[1], *map(int, sys.argv[2:5])
root = bytearray(512)
struct.pack_into('>L', root, 0x1C2, total)              # hd_siz
struct.pack_into('>B3sLL', root, 0x1C6,                 # part[0]
                 0x01, b'BGM', start, size)             # flg,id,st,siz
with open(image, 'r+b') as f:
    f.write(root)
PYEOF
fi

# single FAT16 filesystem in the partition: 64 sectors (32 KB) per
# cluster keeps a 1 GB partition well below the TOS limit of 65524
# clusters
mkfs.fat -F 16 -s 64 -n EMUTEST \
         --offset "$PSTART" "$IMAGE" $((PSIZE / 2)) >/dev/null

echo "created $TYPE image: $IMAGE (${SIZE_MB} MB, FAT16 partition at" \
     "sector $PSTART, $PSIZE sectors)"
