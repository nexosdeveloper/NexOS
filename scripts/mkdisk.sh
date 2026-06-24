#!/bin/bash
set -e

IMG="disk.img"
SIZE_MB=$1
[ -z "$SIZE_MB" ] && SIZE_MB=64

rm -f "$IMG"
dd if=/dev/zero of="$IMG" bs=1M count=$SIZE_MB 2>/dev/null

mkfs.fat -F32 "$IMG" >/dev/null 2>&1

echo "NexOS - Persistent Disk Storage
============================
This file verifies disk read works!" | mcopy -i "$IMG" - ::welcome.txt

echo "NexOS v0.1 - Disk subsystem
Features:
- ATA PIO (primary master)
- FAT32 filesystem driver
- Shell commands: disk mount, ls, cat, info
- Persists across reboots" | mcopy -i "$IMG" - ::readme.txt

echo "Created $IMG ($SIZE_MB MB, FAT32)"
