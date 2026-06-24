ARCH   ?= i686
CC      = gcc
AS      = nasm
LD      = gcc

CFLAGS  = -std=gnu11 -ffreestanding -nostdlib -fno-stack-protector -Wall -Wextra -O2 -g -m32 -march=i686
CFLAGS += -Ikernel/include
ASFLAGS = -f elf32
LDFLAGS = -ffreestanding -nostdlib -m32 -no-pie -T boot/linker.ld -lgcc

KERNEL_OBJS = \
	kernel/kernel.o \
	kernel/vga.o \
	kernel/framebuf.o \
	kernel/serial.o \
	kernel/shell.o \
	kernel/gdt.o \
	kernel/gdt_flush.o \
	kernel/idt.o \
	kernel/idt_load.o \
	kernel/isr.o \
	kernel/interrupt.o \
	kernel/keyboard.o \
	kernel/timer.o \
	kernel/cpuid.o \
	kernel/rtc.o \
	kernel/pci.o \
	kernel/acpi.o \
	kernel/vfs.o \
	kernel/wifi.o \
	kernel/desktop.o \
	kernel/ata.o \
	kernel/fat32.o \
	kernel/disk.o \
	kernel/rtl8139.o \
	kernel/pkg.o \
	kernel/apla.o \
	boot/boot.o

KERNEL = nexos.bin
ISO    = nexos.iso
OVMF   = OVMF.4m.fd

.PHONY: all clean run run-term run-nog run-kernel iso disk run-disk \
        dd-img dd-img-bios run-dd run-dd-term run-dd-bios clean-img \
        run-uefi run-uefi-term clean-all src serve

all: $(KERNEL)

$(KERNEL): $(KERNEL_OBJS) boot/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJS)

kernel/%.o: kernel/%.c
	$(CC) $(CFLAGS) -c $< -o $@

boot/boot.o: boot/boot.asm
	$(AS) $(ASFLAGS) $< -o $@

kernel/%.o: kernel/%.asm
	$(AS) $(ASFLAGS) $< -o $@

clean:
	rm -f $(KERNEL_OBJS) $(KERNEL) $(ISO) nexos.img nexos-uefi.img nexos-bios.img
	rm -rf iso iso-uefi

# === BIOS targets (ISO) ===

run: $(ISO)
	qemu-system-i386 -cdrom $(ISO)

run-term: $(ISO)
	qemu-system-i386 -cdrom $(ISO) -display none -serial stdio

run-nog: $(ISO)
	qemu-system-i386 -cdrom $(ISO) -nographic

run-kernel: $(KERNEL)
	qemu-system-i386 -kernel $(KERNEL)

iso: $(ISO)

$(ISO): $(KERNEL)
	mkdir -p iso/boot/grub
	cp $(KERNEL) iso/boot/
	cp boot/grub.cfg iso/boot/grub/
	grub-mkrescue -o $(ISO) iso

# === BIOS targets (disk image) ===

dd-img-bios: nexos-bios.img

nexos-bios.img: $(KERNEL)
	@scripts/dd-img.sh bios

run-dd-bios: nexos-bios.img
	qemu-system-i386 -hda nexos-bios.img -serial stdio

# === UEFI targets ===

dd-img: nexos-uefi.img

nexos-uefi.img: $(KERNEL)
	@scripts/dd-img.sh uefi

run-uefi: nexos-uefi.img
	qemu-system-x86_64 -bios $(OVMF) -hda nexos-uefi.img

run-uefi-term: nexos-uefi.img
	qemu-system-x86_64 -bios $(OVMF) -hda nexos-uefi.img -serial stdio

# === Legacy aliases ===

run-dd: nexos-bios.img
	qemu-system-i386 -hda nexos-bios.img -serial stdio

clean-img:
	rm -f nexos.img nexos-uefi.img nexos-bios.img

clean-all: clean clean-img
	rm -rf iso iso-uefi

# === FAT32 disk image (persistent storage) ===

disk: disk.img

disk.img:
	@echo "Creating FAT32 disk image (requires sudo)..."
	@scripts/mkdisk.sh

run-disk: $(ISO) disk.img
	qemu-system-i386 -cdrom $(ISO) -hda disk.img -boot d

# === Source tarball ===

SRC_TAR = nexos-src.tar.gz

src: $(SRC_TAR)

$(SRC_TAR):
	tar czf $(SRC_TAR) --exclude='*.o' --exclude='*.bin' --exclude='*.iso' --exclude='*.img' --exclude='iso' --exclude='node_modules' \
		boot/ kernel/ website/ netlify/ scripts/ Makefile

# === Website ===

serve:
	@echo "Starting NexOS website at http://localhost:3000"
	@node website/server.js
