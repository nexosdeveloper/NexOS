#!/bin/bash
set -e

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="$ROOT_DIR/nexos.bin"
GRUB_CFG="$ROOT_DIR/boot/grub.cfg"
SIZE_MB=256

MODE="${1:-uefi}"

# Set output filename based on mode
if [ "$MODE" = "bios" ]; then
    OUTPUT="$ROOT_DIR/nexos-bios.img"
else
    OUTPUT="$ROOT_DIR/nexos-uefi.img"
fi

if [ ! -f "$KERNEL" ]; then
    echo "Error: $KERNEL not found. Run 'make' first."
    exit 1
fi

echo "Creating NexOS image: $OUTPUT ($SIZE_MB MB, $MODE)"

rm -f "$OUTPUT"
dd if=/dev/zero of="$OUTPUT" bs=1M count="$SIZE_MB" status=none

ESP_SIZE_MB=128
DATA_START=$(( 1 + ESP_SIZE_MB ))

if [ "$MODE" = "uefi" ]; then
    # === UEFI (GPT + GRUB x86_64-efi) ===
    parted -s "$OUTPUT" mklabel gpt
    parted -s "$OUTPUT" mkpart "EFI" fat32 1MiB "${ESP_SIZE_MB}MiB"
    parted -s "$OUTPUT" set 1 esp on
    parted -s "$OUTPUT" mkpart "NexOS" fat32 "${DATA_START}MiB" 100%

    # ESP offset
    ESP_OFFSET=1M
    # Data partition offset in bytes
    DATA_OFFSET="${DATA_START}M"
    # Data partition start sector
    DATA_SECTOR=$(( DATA_START * 1024 * 1024 / 512 ))

    # Format partitions
    mkfs.fat -F32 --offset=2048 "$OUTPUT" >/dev/null 2>&1
    mkfs.fat -F32 --offset="$DATA_SECTOR" "$OUTPUT" >/dev/null 2>&1

    # Build GRUB EFI
    GRUB_EFI=$(mktemp)
    grub-mkimage -O x86_64-efi -p "(hd0,gpt2)/boot/grub" -o "$GRUB_EFI" \
        fat part_gpt normal boot multiboot2 configfile \
        efi_gop efi_uga video_fb video_bochs video_cirrus \
        gfxterm serial terminal >/dev/null 2>&1

    # Copy GRUB to ESP
    mmd -i "${OUTPUT}@@${ESP_OFFSET}" ::/EFI ::/EFI/BOOT >/dev/null 2>&1
    mcopy -i "${OUTPUT}@@${ESP_OFFSET}" "$GRUB_EFI" ::/EFI/BOOT/BOOTX64.EFI >/dev/null 2>&1
    rm -f "$GRUB_EFI"
    echo "  GRUB x86_64-efi installed on ESP"

    # Copy kernel + config to data partition
    mmd -i "${OUTPUT}@@${DATA_OFFSET}" ::/boot ::/boot/grub >/dev/null 2>&1
    mcopy -i "${OUTPUT}@@${DATA_OFFSET}" "$KERNEL" ::/boot/ >/dev/null 2>&1
    mcopy -i "${OUTPUT}@@${DATA_OFFSET}" "$GRUB_CFG" ::/boot/grub/ >/dev/null 2>&1
    echo "  Kernel + config on data partition"

else
    # === BIOS (MBR + GRUB i386-pc) ===
    parted -s "$OUTPUT" mklabel msdos
    parted -s "$OUTPUT" mkpart primary fat32 1MiB 100%
    parted -s "$OUTPUT" set 1 boot on

    # Write boot.img (first 440 bytes) to MBR
    dd if=/usr/lib/grub/i386-pc/boot.img of="$OUTPUT" bs=1 count=440 conv=notrunc status=none

    # Patch kernel_sector at offset 0x5C to point to sector 1
    printf '\x01\x00\x00\x00' | dd of="$OUTPUT" bs=1 seek=92 count=4 conv=notrunc status=none

    # Build core.img
    CORE_IMG=$(mktemp)
    grub-mkimage -O i386-pc -p '(hd0,msdos1)/boot/grub' -o "$CORE_IMG" \
        biosdisk part_msdos fat multiboot multiboot2 >/dev/null 2>&1
    CORE_SIZE=$(stat -c%s "$CORE_IMG")
    CORE_SECTORS=$(( (CORE_SIZE + 511) / 512 ))
    dd if="$CORE_IMG" of="$OUTPUT" bs=512 seek=1 count="$CORE_SECTORS" conv=notrunc status=none
    rm -f "$CORE_IMG"
    echo "  GRUB boot.img + core.img ($CORE_SECTORS sectors) written"

    # Format and copy files
    mkfs.fat -F32 --offset=2048 "$OUTPUT" >/dev/null 2>&1
    mmd -i "${OUTPUT}@@1M" ::/boot ::/boot/grub ::/boot/grub/i386-pc >/dev/null 2>&1
    mcopy -i "${OUTPUT}@@1M" "$KERNEL" ::/boot/ >/dev/null 2>&1
    mcopy -i "${OUTPUT}@@1M" "$GRUB_CFG" ::/boot/grub/ >/dev/null 2>&1
    mcopy -i "${OUTPUT}@@1M" /usr/lib/grub/i386-pc/*.mod ::/boot/grub/i386-pc/ >/dev/null 2>&1
    echo "  FAT32 formatted, files + GRUB modules copied"
fi

echo ""
echo "Created $OUTPUT ($SIZE_MB MB)"
echo ""
if [ "$MODE" = "uefi" ]; then
    echo "Boot: UEFI (x86_64)"
    echo "Test: qemu-system-x86_64 -bios OVMF.4m.fd -hda $OUTPUT"
else
    echo "Boot: BIOS/Legacy"
    echo "Test with disk: qemu-system-i386 -hda $OUTPUT -serial stdio"
    echo "Write to USB: dd if=$OUTPUT of=/dev/sdX bs=4M status=progress"
fi
echo ""
