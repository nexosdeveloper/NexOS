#include "include/vga.h"
#include "include/gdt.h"
#include "include/idt.h"
#include "include/isr.h"
#include "include/keyboard.h"
#include "include/timer.h"
#include "include/serial.h"
#include "include/shell.h"
#include "include/desktop.h"
#include "include/port.h"
#include "include/disk.h"
#include "include/rtl8139.h"
#include "include/pkg.h"

void kernel_main(uint32_t magic, uint32_t mbi_addr) {
    serial_init();
    serial_writestring("NexOS v0.6 booting...\n");

    vga_init_mbi(magic, (void *)mbi_addr);
    vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLUE));
    vga_clear();

    vga_writestring("NexOS v0.6 - Minimal Kernel\n");
    vga_writestring("============================\n\n");
    serial_writestring("NexOS v0.6 - Minimal Kernel\n");

    gdt_init();
    vga_writestring("[OK] GDT initialized\n");
    serial_writestring("[OK] GDT initialized\n");

    idt_init();
    vga_writestring("[OK] IDT initialized\n");
    serial_writestring("[OK] IDT initialized\n");

    isr_init();
    serial_enable_irq();
    vga_writestring("[OK] ISR/IRQ initialized\n");
    serial_writestring("[OK] ISR/IRQ initialized\n");

    keyboard_init();
    vga_writestring("[OK] Keyboard initialized\n");
    serial_writestring("[OK] Keyboard initialized\n");
    vga_flush();

    timer_init(100);
    vga_writestring("[OK] Timer initialized (100Hz)\n\n");
    serial_writestring("[OK] Timer initialized (100Hz)\n\n");

    vga_writestring("Probing disk...\n");
    vga_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLUE));
    disk_mount();
    vga_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLUE));

    vga_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLUE));

    /* RTL8139 NIC */
    if (rtl8139_init() == 0) {
        uint8_t mac[6];
        rtl8139_get_mac(mac);
        vga_writestring("\n[NET] RTL8139: ");
        serial_writestring("\n[NET] RTL8139: ");
        for (int i = 0; i < 6; i++) {
            const char *dig = "0123456789ABCDEF";
            char hex[3] = { dig[(mac[i] >> 4) & 0xF], dig[mac[i] & 0xF], '\0' };
            vga_writestring(hex);
            serial_writestring(hex);
            if (i < 5) { vga_putchar(':'); serial_putchar(':'); }
        }
        const char *link = rtl8139_link_up() ? "UP" : "DOWN";
        vga_writestring(" Link: ");
        vga_writestring(link);
        vga_putchar('\n');
        serial_writestring(" Link: ");
        serial_writestring(link);
        serial_putchar('\n');
    } else {
        vga_writestring("\n[NET] No RTL8139 found\n");
        serial_writestring("\n[NET] No RTL8139 found\n");
    }

    shell_init();

    pkg_init();

    pkg_write("Calc", "1.0", "Simple calculator", "C", "apla:calc",
        "var a = 0\n"
        "var b = 0\n"
        ":start\n"
        "  print \"Calc v1.0\"\n"
        "  print \"==========\"\n"
        "  print \"Enter first number: \"\n"
        "  input a\n"
        "  print \"Enter second number: \"\n"
        "  input b\n"
        "  set c = a + b\n"
        "  print \"a + b = \"\n"
        "  print c\n"
        "  print \"\"\n"
        "  print \"Press Enter for menu, Q to quit\"\n"
        "  input k\n"
        "  if k = q\n"
        "  end\n"
        "  goto start\n");

    pkg_write("KBCtrl", "1.0", "Keyboard controller driver", "K", "apldr:kbctrl",
        "APLAdr\n"
        "background.service(kbctrl)\n"
        ":start.service\n"
        "  print \"KBC Driver v1.0\"\n"
        "  print \"================\"\n"
        ":loop\n"
        "  inb 0x64, s\n"
        "  set f = s & 1\n"
        "  if f = 1\n"
        "  goto read\n"
        "  goto loop\n"
        ":read\n"
        "  inb 0x60, d\n"
        "  print \"Scancode: \"\n"
        "  print d\n"
        "  goto loop\n"
        "end\n");

    pkg_write("Guess", "1.0", "Guess the number", "?", "apla:guess",
        "var secret = 7\n"
        ":start\n"
        "  print \"Guess (1-10): \"\n"
        "  input n\n"
        "  if n > secret\n"
        "  goto high\n"
        "  if n < secret\n"
        "  goto low\n"
        "  print \"Correct!\"\n"
        "  end\n"
        ":high\n"
        "  print \"Too high!\"\n"
        "  goto start\n"
        ":low\n"
        "  print \"Too low!\"\n"
        "  goto start\n");
    desktop_run();
    shell_run();
}
