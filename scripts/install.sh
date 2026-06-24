#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
KERNEL="$ROOT_DIR/nexos.bin"
GRUB_CFG="$ROOT_DIR/boot/grub.cfg"
SIZE_MB=256
MODE="uefi"

if [ "$(id -u)" -ne 0 ]; then
    echo "This script must be run as root (sudo)."
    echo "  sudo $0 [OPTIONS] [DEVICE]"
    exit 1
fi

usage() {
    echo "Usage: $0 [OPTIONS] [DEVICE]"
    echo ""
    echo "Options:"
    echo "  -b           BIOS/Legacy mode (default: UEFI)"
    echo "  -o FILE      Output image file"
    echo "  -s SIZE      Size in MB (default: 256)"
    echo ""
    echo "If DEVICE is given (e.g., /dev/sdb), install directly to device."
    echo "Otherwise, creates a bootable disk image."
    echo ""
    echo "Examples:"
    echo "  $0                    Create nexos-uefi.img (UEFI)"
    echo "  $0 -b                 Create nexos.img (BIOS)"
    echo "  $0 /dev/sdb           Install to device (UEFI)"
    echo "  $0 -b /dev/sdb        Install to device (BIOS)"
    exit 1
}

while getopts "bo:s:" opt; do
    case $opt in
        b) MODE="bios" ;;
        o) OUTPUT="$OPTARG" ;;
        s) SIZE_MB="$OPTARG" ;;
        *) usage ;;
    esac
done
shift $((OPTIND-1))

TARGET_DEV="$1"
OUTPUT="${OUTPUT:-$ROOT_DIR/nexos${MODE:+-${MODE}}.img}"

if [ ! -f "$KERNEL" ]; then
    echo "Error: $KERNEL not found. Run 'make' first."
    exit 1
fi

if [ ! -f "$GRUB_CFG" ]; then
    echo "Error: $GRUB_CFG not found."
    exit 1
fi

which grub-install >/dev/null 2>&1 || { echo "Error: grub-install not found"; exit 1; }
which mkfs.fat    >/dev/null 2>&1 || { echo "Error: mkfs.fat not found (install dosfstools)"; exit 1; }

WORK_DIR=$(mktemp -d)
cleanup() { rm -rf "$WORK_DIR"; }
trap cleanup EXIT

if [ -n "$TARGET_DEV" ]; then
    DEV="$TARGET_DEV"
    echo "Installing NexOS to $DEV ($MODE)..."
    if [ ! -b "$DEV" ]; then
        echo "Error: $DEV is not a block device"
        exit 1
    fi
    if mount | grep -q "$DEV"; then
        echo "Error: $DEV is mounted. Unmount first."
        exit 1
    fi

    if [ "$MODE" = "uefi" ]; then
        parted -s "$DEV" mklabel gpt
        parted -s "$DEV" mkpart "EFI" fat32 1MiB 129MiB
        parted -s "$DEV" set 1 esp on
        parted -s "$DEV" mkpart "NexOS" fat32 129MiB 100%
        sleep 1
        mkfs.fat -F32 -n "NEXOS-ESP" "${DEV}1" >/dev/null 2>&1
        mkfs.fat -F32 -n "NEXOS-DATA" "${DEV}2" >/dev/null 2>&1
        mount "${DEV}2" "$WORK_DIR"
        mkdir -p "$WORK_DIR/boot/grub"
        cp "$KERNEL" "$WORK_DIR/boot/"
        cp "$GRUB_CFG" "$WORK_DIR/boot/grub/"
        mkdir -p "$WORK_DIR/repos"
        sync
        umount "$WORK_DIR"
        mount "${DEV}1" "$WORK_DIR"
        grub-install --target=x86_64-efi --efi-directory="$WORK_DIR" --boot-directory="$ROOT_DIR/data-boot" --removable "$DEV" 2>/dev/null
        # Copy BOOTX64.EFI manually as fallback
        if [ ! -f "$WORK_DIR/EFI/BOOT/BOOTX64.EFI" ]; then
            mkdir -p "$WORK_DIR/EFI/BOOT"
            grub-mkimage -O x86_64-efi -p "(hd0,gpt2)/boot/grub" -o "$WORK_DIR/EFI/BOOT/BOOTX64.EFI" \
                fat part_gpt normal boot multiboot multiboot2 configfile >/dev/null 2>&1
        fi
        sync
        umount "$WORK_DIR"
    else
        parted -s "$DEV" mklabel msdos
        parted -s "$DEV" mkpart primary fat32 1MiB 100%
        parted -s "$DEV" set 1 boot on
        sleep 1
        mkfs.fat -F32 -n "NEXOS" "${DEV}1" >/dev/null 2>&1
        mount "${DEV}1" "$WORK_DIR"
        grub-install --target=i386-pc --boot-directory="$WORK_DIR/boot" "$DEV" 2>/dev/null
        cp "$KERNEL" "$WORK_DIR/boot/"
        cp "$GRUB_CFG" "$WORK_DIR/boot/grub/"
        mkdir -p "$WORK_DIR/repos"
        sync
        umount "$WORK_DIR"
    fi
    echo "Installed successfully to $DEV ($MODE)"
else
    echo "Creating bootable disk image: $OUTPUT ($SIZE_MB MB, $MODE)"
    rm -f "$OUTPUT"
    dd if=/dev/zero of="$OUTPUT" bs=1M count="$SIZE_MB" 2>/dev/null

    if [ "$MODE" = "uefi" ]; then
        parted -s "$OUTPUT" mklabel gpt
        parted -s "$OUTPUT" mkpart "EFI" fat32 1MiB 129MiB
        parted -s "$OUTPUT" set 1 esp on
        parted -s "$OUTPUT" mkpart "NexOS" fat32 129MiB 100%

        LOOP=$(losetup --show -P -f "$OUTPUT")
        echo "  Loop device: $LOOP"
        sleep 0.5
        mkfs.fat -F32 -n "NEXOS-ESP" "${LOOP}p1" >/dev/null 2>&1
        mkfs.fat -F32 -n "NEXOS-DATA" "${LOOP}p2" >/dev/null 2>&1

        mount "${LOOP}p2" "$WORK_DIR"
        mkdir -p "$WORK_DIR/boot/grub"
        cp "$KERNEL" "$WORK_DIR/boot/"
        cp "$GRUB_CFG" "$WORK_DIR/boot/grub/"
        mkdir -p "$WORK_DIR/repos"
        sync
        umount "$WORK_DIR"

        mount "${LOOP}p1" "$WORK_DIR"
        grub-install --target=x86_64-efi --efi-directory="$WORK_DIR" --boot-directory="$ROOT_DIR/data-boot" --removable "$LOOP" 2>/dev/null || true
        if [ ! -f "$WORK_DIR/EFI/BOOT/BOOTX64.EFI" ]; then
            mkdir -p "$WORK_DIR/EFI/BOOT"
            grub-mkimage -O x86_64-efi -p "(hd0,gpt2)/boot/grub" -o "$WORK_DIR/EFI/BOOT/BOOTX64.EFI" \
                fat part_gpt normal boot multiboot multiboot2 configfile >/dev/null 2>&1
        fi
        sync
        umount "$WORK_DIR"
        losetup -d "$LOOP"

        echo "Created UEFI image: $OUTPUT"
        echo "Test: qemu-system-x86_64 -bios OVMF.4m.fd -hda $OUTPUT"
    else
        parted -s "$OUTPUT" mklabel msdos
        parted -s "$OUTPUT" mkpart primary fat32 1MiB 100%
        parted -s "$OUTPUT" set 1 boot on

        LOOP=$(losetup --show -P -f "$OUTPUT")
        echo "  Loop device: $LOOP"
        sleep 0.5
        mkfs.fat -F32 -n "NEXOS" "${LOOP}p1" >/dev/null 2>&1
        mount "${LOOP}p1" "$WORK_DIR"
        grub-install --target=i386-pc --boot-directory="$WORK_DIR/boot" "$LOOP" 2>/dev/null
        cp "$KERNEL" "$WORK_DIR/boot/"
        cp "$GRUB_CFG" "$WORK_DIR/boot/grub/"
        mkdir -p "$WORK_DIR/repos"
        sync
        umount "$WORK_DIR"
        losetup -d "$LOOP"

        echo "Created BIOS image: $OUTPUT"
        echo "Write to USB: dd if=$OUTPUT of=/dev/sdX bs=4M status=progress"
    fi
fi
