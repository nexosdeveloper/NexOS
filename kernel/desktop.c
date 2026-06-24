#include "include/vga.h"
#include "include/keyboard.h"
#include "include/serial.h"
#include "include/vfs.h"
#include "include/shell.h"
#include "include/cpuid.h"
#include "include/rtc.h"
#include "include/pci.h"
#include "include/pkg.h"
#include "include/apla.h"
#include "include/acpi.h"

#define VGA_W ((int)vga_get_width())
#define VGA_H ((int)vga_get_height())

extern volatile uint32_t tick_count;

#define MAX_APPS 32
#define BUILTIN_APPS 7

static const char *builtin_names[BUILTIN_APPS] = {
    "Files", "SysInfo", "About", "Shell", "AppStore", "Reboot", "Shutdown"
};
static const char *builtin_icons[BUILTIN_APPS] = {
    "[#]", "[i]", "[!]", "[]>", "[+]", "[~]", "[_]"
};

static int app_count;
static const char *app_names[MAX_APPS];
static const char *app_icons[MAX_APPS];
static struct { int is_builtin; int index; } app_map[MAX_APPS];
static int selection;

static int s_len(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int strncmp(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (a[i] == '\0') return 0;
    }
    return 0;
}

static int pending_key = -1;

static int read_key(void) {
    if (pending_key >= 0) {
        int k = pending_key;
        pending_key = -1;
        return k;
    }
    return keyboard_readkey();
}

static void rebuild_app_list(void) {
    app_count = 0;
    for (int i = 0; i < BUILTIN_APPS && app_count < MAX_APPS; i++) {
        app_names[app_count] = builtin_names[i];
        app_icons[app_count] = builtin_icons[i];
        app_map[app_count].is_builtin = 1;
        app_map[app_count].index = i;
        app_count++;
    }
    inode_t *apps_dir = vfs_resolve("/apps");
    if (apps_dir && apps_dir->type == VFS_DIR) {
        for (int i = 0; i < apps_dir->child_count && app_count < MAX_APPS; i++) {
            inode_t *dir = apps_dir->children[i];
            if (dir->type != VFS_DIR) continue;

            char path[128];
            int pi = 0;
            path[pi++] = '/'; path[pi++] = 'a'; path[pi++] = 'p'; path[pi++] = 'p'; path[pi++] = 's'; path[pi++] = '/';
            int j = 0;
            while (dir->name[j] && pi < 116) path[pi++] = dir->name[j++];
            path[pi++] = '/'; path[pi++] = 'p'; path[pi++] = 'a'; path[pi++] = 'c'; path[pi++] = 'k';
            path[pi++] = 'a'; path[pi++] = 'g'; path[pi++] = 'e'; path[pi++] = '.'; path[pi++] = 'n'; path[pi++] = 'x';
            path[pi] = '\0';

            inode_t *nf = vfs_resolve(path);
            if (!nf || nf->type != VFS_FILE) continue;

            nx_package_t pkg;
            if (parse_nx(nf, &pkg) != 0) continue;

            int found = 0;
            for (int k = 0; k < app_count; k++) {
                if (!app_map[k].is_builtin && strcmp(app_names[k], pkg.name) == 0)
                    { found = 1; break; }
            }
            if (found) continue;

            app_names[app_count] = dir->name;
            app_icons[app_count] = pkg.icon[0] ? (const char *)pkg.icon : "[*]";
            app_map[app_count].is_builtin = 0;
            app_map[app_count].index = i;
            app_count++;
        }
    }
}

#define BOX_TL 0xDA
#define BOX_TR 0xBF
#define BOX_BL 0xC0
#define BOX_BR 0xD9
#define BOX_H  0xC4
#define BOX_V  0xB3

static uint8_t RAINBOW_FG[12] = {
    VGA_COLOR_LIGHT_RED, VGA_COLOR_LIGHT_MAGENTA, VGA_COLOR_LIGHT_BLUE,
    VGA_COLOR_LIGHT_CYAN, VGA_COLOR_LIGHT_GREEN, VGA_COLOR_LIGHT_BROWN,
    VGA_COLOR_MAGENTA, VGA_COLOR_BLUE, VGA_COLOR_GREEN, VGA_COLOR_CYAN,
    VGA_COLOR_LIGHT_RED, VGA_COLOR_LIGHT_MAGENTA,
};

static void draw_title_bar(void) {
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, 0, ' ', VGA_COLOR_WHITE, VGA_COLOR_BROWN);
    vga_putchar_at(0, 0, BOX_TL, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    const char *brand = " NexOS v0.6 ";
    for (int i = 0; brand[i]; i++)
        vga_putchar_at(i + 1, 0, brand[i], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BROWN);
    vga_putchar_at(12, 0, BOX_V, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    const char *tag = "Desktop";
    for (int i = 0; tag[i]; i++)
        vga_putchar_at(14 + i, 0, tag[i], VGA_COLOR_WHITE, VGA_COLOR_BROWN);

    uint32_t sec_total = tick_count / 100;
    uint32_t up_min = sec_total / 60;
    uint32_t up_hr = up_min / 60;
    uint32_t up_min_r = up_min % 60;
    char uptbuf[16];
    int ui = 0;
    uptbuf[ui++] = '0'+(up_hr/10); uptbuf[ui++] = '0'+(up_hr%10);
    uptbuf[ui++] = 'h'; uptbuf[ui++] = ' ';
    uptbuf[ui++] = '0'+(up_min_r/10); uptbuf[ui++] = '0'+(up_min_r%10);
    uptbuf[ui++] = 'm'; uptbuf[ui] = '\0';
    int upt_x = 22;
    for (int i = 0; uptbuf[i]; i++)
        vga_putchar_at(upt_x + i, 0, uptbuf[i], VGA_COLOR_LIGHT_GREY, VGA_COLOR_BROWN);

    /* Memory bar */
    int ncount = vfs_get_node_count();
    int nmax = vfs_get_max_nodes();

    /* dused and dmax unused for now */
    int pct = (ncount * 100) / (nmax > 0 ? nmax : 1);
    int bar_w = 6;
    int filled = (pct * bar_w) / 100;
    if (filled > bar_w) filled = bar_w;
    vga_putchar_at(29, 0, BOX_V, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    for (int b = 0; b < bar_w; b++) {
        char ch = (b < filled) ? 0xDB : 0xB0;
        vga_putchar_at(31 + b, 0, ch, VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BROWN);
    }
    char pctbuf[4];
    pctbuf[0] = '0' + (pct / 10);
    pctbuf[1] = '0' + (pct % 10);
    pctbuf[2] = '%';
    pctbuf[3] = '\0';
    for (int i = 0; pctbuf[i]; i++)
        vga_putchar_at(38 + i, 0, pctbuf[i], VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BROWN);

    rtc_time_t t;
    rtc_read(&t);
    char tb[9];
    tb[0] = '0' + (t.hour / 10);
    tb[1] = '0' + (t.hour % 10);
    tb[2] = ':';
    tb[3] = '0' + (t.minute / 10);
    tb[4] = '0' + (t.minute % 10);
    tb[5] = ':';
    tb[6] = '0' + (t.second / 10);
    tb[7] = '0' + (t.second % 10);
    tb[8] = '\0';
    int xp = VGA_W - 9;
    vga_putchar_at(xp - 1, 0, BOX_V, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    for (int i = 0; i < 8; i++)
        vga_putchar_at(xp + i, 0, tb[i], VGA_COLOR_LIGHT_GREY, VGA_COLOR_BROWN);
    vga_putchar_at(VGA_W - 1, 0, BOX_TR, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
}

static void draw_app_grid(void) {
    uint8_t bg_color = VGA_COLOR_BROWN;
    for (int y = 2; y < VGA_H - 2; y++)
        for (int x = 0; x < VGA_W; x++)
            vga_putchar_at(x, y, ' ', VGA_COLOR_WHITE, bg_color);

    int cols_per_app = 10;
    int apps_per_row = 7;
    int grid_start_x = 3;

    for (int i = 0; i < app_count; i++) {
        int col = grid_start_x + (i % apps_per_row) * (cols_per_app + 1);
        int row = 2 + (i / apps_per_row) * 4;
        if (row > 21) break;

        int sel = (i == selection);
        uint8_t box_bg = sel ? VGA_COLOR_DARK_GREY : bg_color;
        uint8_t box_fg = RAINBOW_FG[i % 12];
        uint8_t text_fg = sel ? VGA_COLOR_WHITE : box_fg;

        for (int yy = 0; yy < 3; yy++)
            for (int xx = 0; xx < cols_per_app; xx++)
                vga_putchar_at(col + xx, row + yy, ' ', text_fg, box_bg);

        vga_putchar_at(col, row, BOX_TL, box_fg, box_bg);
        for (int xx = col + 1; xx < col + cols_per_app - 1; xx++)
            vga_putchar_at(xx, row, BOX_H, box_fg, box_bg);
        vga_putchar_at(col + cols_per_app - 1, row, BOX_TR, box_fg, box_bg);

        vga_putchar_at(col, row + 1, BOX_V, box_fg, box_bg);
        vga_putchar_at(col + cols_per_app - 1, row + 1, BOX_V, box_fg, box_bg);

        vga_putchar_at(col, row + 2, BOX_BL, box_fg, box_bg);
        for (int xx = col + 1; xx < col + cols_per_app - 1; xx++)
            vga_putchar_at(xx, row + 2, BOX_H, box_fg, box_bg);
        vga_putchar_at(col + cols_per_app - 1, row + 2, BOX_BR, box_fg, box_bg);

        const char *icon = app_icons[i];
        int il = s_len(icon);
        int ix = col + (cols_per_app - il) / 2;
        for (int j = 0; j < il; j++)
            vga_putchar_at(ix + j, row + 1, icon[j], text_fg, box_bg);

        if (sel && il < cols_per_app - 2)
            vga_putchar_at(ix + il, row + 1, ' ', text_fg, box_bg);

        const char *an = app_names[i];
        int nl = s_len(an);
        int rem = 0;
        if (sel) {
            for (int xx = col + 1; xx < col + cols_per_app - 1 && rem < 20; xx++) {
                char c = (rem < nl) ? an[rem] : ' ';
                vga_putchar_at(xx, row + 2, c, VGA_COLOR_WHITE, VGA_COLOR_DARK_GREY);
                rem++;
            }
        }
    }
}

static void draw_taskbar(void) {
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, VGA_H - 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, VGA_H - 2, BOX_H, VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);

    int xp = 1;
    for (int i = 0; i < app_count && i < 9 && xp < 75; i++) {
        int sel = (i == selection);
        uint8_t fg = sel ? RAINBOW_FG[i] : VGA_COLOR_LIGHT_GREY;
        vga_putchar_at(xp++, VGA_H - 2, '1' + i, fg, VGA_COLOR_BLACK);
        vga_putchar_at(xp++, VGA_H - 2, ':', VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
        int j = 0;
        while (app_names[i][j] && xp < 75) {
            vga_putchar_at(xp++, VGA_H - 2, app_names[i][j], fg, VGA_COLOR_BLACK);
            j++;
        }
        vga_putchar_at(xp++, VGA_H - 2, ' ', VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    }
}

static void draw_hint_bar(void) {
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, VGA_H - 1, ' ', VGA_COLOR_WHITE, VGA_COLOR_BROWN);
    vga_putchar_at(0, VGA_H - 1, BOX_BL, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    const char *hint = " Arrows:move  Num:launch  Enter:open  F1:help  Esc:exit";
    for (int i = 0; hint[i] && i < VGA_W - 2; i++)
        vga_putchar_at(1 + i, VGA_H - 1, hint[i], VGA_COLOR_LIGHT_GREY, VGA_COLOR_BROWN);
    vga_putchar_at(VGA_W - 1, VGA_H - 1, BOX_BR, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    vga_move_cursor(0, 0);
}

static void draw_desktop(void) {
    rebuild_app_list();
    draw_title_bar();
    draw_app_grid();
    draw_taskbar();
    draw_hint_bar();
    vga_flush();
}

static void app_header(const char *title) {
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, 0, ' ', VGA_COLOR_WHITE, VGA_COLOR_BROWN);
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, 1, ' ', VGA_COLOR_WHITE, VGA_COLOR_BROWN);
    int len = s_len(title);
    int left = (VGA_W - len) / 2;
    vga_putchar_at(0, 0, BOX_TL, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    for (int i = 0; title[i]; i++)
        vga_putchar_at(left + i, 0, title[i], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BROWN);
    rtc_time_t t;
    rtc_read(&t);
    char tb[9];
    tb[0] = '0' + (t.hour / 10); tb[1] = '0' + (t.hour % 10);
    tb[2] = ':'; tb[3] = '0' + (t.minute / 10);
    tb[4] = '0' + (t.minute % 10); tb[5] = ':';
    tb[6] = '0' + (t.second / 10); tb[7] = '0' + (t.second % 10);
    tb[8] = '\0';
    vga_putchar_at(VGA_W - 9, 0, BOX_V, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    for (int i = 0; i < 8; i++)
        vga_putchar_at(VGA_W - 8 + i, 0, tb[i], VGA_COLOR_LIGHT_GREY, VGA_COLOR_BROWN);
    vga_putchar_at(VGA_W - 1, 0, BOX_TR, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
}

static void app_hint(const char *text) {
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, VGA_H - 1, ' ', VGA_COLOR_WHITE, VGA_COLOR_BROWN);
    vga_putchar_at(0, VGA_H - 1, BOX_BL, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    int bold = 0;
    for (int i = 0, xp = 1; text[i] && xp < VGA_W - 1; i++) {
        if (text[i] == '[') { bold = 1; continue; }
        if (text[i] == ']') { bold = 0; continue; }
        uint8_t fg = bold ? VGA_COLOR_LIGHT_BROWN : VGA_COLOR_LIGHT_GREY;
        vga_putchar_at(xp++, VGA_H - 1, text[i], fg, VGA_COLOR_BROWN);
    }
    vga_putchar_at(VGA_W - 1, VGA_H - 1, BOX_BR, VGA_COLOR_DARK_GREY, VGA_COLOR_BROWN);
    vga_move_cursor(0, 0);
    vga_flush();
}

static void app_separator(int row) {
    for (int x = 0; x < VGA_W; x++)
        vga_putchar_at(x, row, BOX_H, VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
}

static void run_files(void) {
    keyboard_reset_modifiers();
    keyboard_flush_buffer();
    serial_flush_buffers();
    inode_t *cwd = vfs_get_root();
    int scroll = 0, sel = 0;

    for (;;) {
        vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
        vga_clear();
        app_header(" NexOS File Manager ");

        char path[128];
        int pi = 0;
        inode_t *stack[32];
        int depth = 0;
        inode_t *p = cwd;
        while (p && depth < 32) { stack[depth++] = p; p = p->parent; }
        for (int i = depth - 1; i >= 0; i--) {
            if (pi < 120) path[pi++] = '/';
            for (int j = 0; stack[i]->name[j] && pi < 120; j++)
                path[pi++] = stack[i]->name[j];
        }
        if (pi == 0 && pi < 120) path[pi++] = '/';
        path[pi] = '\0';

        for (int x = 0; x < VGA_W; x++)
            vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_DARK_GREY);
        int pl = s_len(path);
        if (pl > 74) pl = 74;
        for (int i = 0; i < pl; i++)
            vga_putchar_at(1 + i, 2, path[i], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_DARK_GREY);

        int total = cwd->child_count;
        if (sel >= total) sel = total - 1;
        if (sel < 0) sel = 0;
        int max_show = 18;

        for (int i = scroll; i < total && i < scroll + max_show; i++) {
            int line = 4 + i - scroll;
            int is_sel = (i == sel);
            int is_dir = cwd->children[i]->type == VFS_DIR;
            uint8_t rb = RAINBOW_FG[i % 12];
            uint8_t fg = is_sel ? VGA_COLOR_WHITE : (is_dir ? rb : VGA_COLOR_LIGHT_GREY);
            uint8_t bg = is_sel ? VGA_COLOR_DARK_GREY : VGA_COLOR_BLACK;

            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, line, ' ', fg, bg);

            char type_ch = is_dir ? 0x10 : ' ';
            vga_putchar_at(1, line, type_ch, is_dir ? rb : VGA_COLOR_DARK_GREY, bg);

            int nx = 4;
            for (int j = 0; cwd->children[i]->name[j] && nx < 78; j++)
                vga_putchar_at(nx++, line, cwd->children[i]->name[j], fg, bg);
            if (is_dir)
                vga_putchar_at(nx, line, '/', fg, bg);
        }

        app_separator(VGA_H - 2);
        app_hint(" [Arrows]:nav  [Enter]:open  [Bckspc]:up  [Esc]:exit ");

        int key = read_key();

        if (key == KEY_UP && sel > 0) { sel--; if (sel < scroll) scroll = sel; }
        else if (key == KEY_DOWN && sel < total - 1) { sel++; if (sel >= scroll + max_show) scroll = sel - max_show + 1; }
        else if (key == '\n' || key == '\r') {
            if (sel >= 0 && sel < total && cwd->children[sel]->type == VFS_DIR) {
                cwd = cwd->children[sel]; sel = 0; scroll = 0;
            }
        } else if (key == '\b' && cwd->parent && cwd->parent != cwd) {
            cwd = cwd->parent; sel = 0; scroll = 0;
        } else if (key == KEY_ESC || key == KEY_F10) {
            break;
        }
    }
}

static void write_hex_byte(int row, int col, uint8_t val) {
    const char *dig = "0123456789ABCDEF";
    vga_putchar_at(col, row, dig[(val >> 4) & 0xF], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    vga_putchar_at(col+1, row, dig[val & 0xF], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
}

static void run_sysinfo(void) {
    keyboard_reset_modifiers();
    keyboard_flush_buffer();
    serial_flush_buffers();
    for (;;) {
        vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
        vga_clear();
        app_header(" NexOS System Info ");

        int row = 2;
        for (int x = 0; x < VGA_W; x++)
            vga_putchar_at(x, row, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
        const char *vstr = " NexOS v0.6 System Information";
        for (int i = 0; vstr[i]; i++)
            vga_putchar_at(2+i, row, vstr[i], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);

        char vendor[16] = "", brand[64] = "";
        int have_cpuid = cpuid_supported();
        if (have_cpuid) {
            cpuid_get_vendor(vendor, 16);
            cpuid_get_brand(brand, 64);
        }

        rtc_time_t t;
        rtc_read(&t);

        uint32_t sec_total = tick_count / 100;
        uint32_t up_min = sec_total / 60;
        uint32_t up_hr = up_min / 60;
        uint32_t up_sec = sec_total % 60;
        uint32_t up_min_r = up_min % 60;

        char datestr[24];
        int di = 0;
        datestr[di++] = '0'+(t.year/1000); datestr[di++] = '0'+((t.year/100)%10);
        datestr[di++] = '0'+((t.year/10)%10); datestr[di++] = '0'+(t.year%10);
        datestr[di++] = '-'; datestr[di++] = '0'+(t.month/10);
        datestr[di++] = '0'+(t.month%10); datestr[di++] = '-';
        datestr[di++] = '0'+(t.day/10); datestr[di++] = '0'+(t.day%10);
        datestr[di] = '\0';

        const char *labels[] = {"CPU Vendor:", "CPU Model:", "Date:", "Uptime:"};
        const char *values[] = {vendor, brand, datestr, ""};
        char uptbuf[16];
        int ui = 0;
        uptbuf[ui++] = '0'+(up_hr/10); uptbuf[ui++] = '0'+(up_hr%10);
        uptbuf[ui++] = 'h'; uptbuf[ui++] = ' ';
        uptbuf[ui++] = '0'+(up_min_r/10); uptbuf[ui++] = '0'+(up_min_r%10);
        uptbuf[ui++] = 'm'; uptbuf[ui++] = ' ';
        uptbuf[ui++] = '0'+(up_sec/10); uptbuf[ui++] = '0'+(up_sec%10);
        uptbuf[ui++] = 's'; uptbuf[ui] = '\0';

        row = 4;
        for (int i = 0; i < 4; i++) {
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, row + i, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            uint8_t lfg = RAINBOW_FG[i % 12];
            int lx = 2;
            for (int j = 0; labels[i][j]; j++)
                vga_putchar_at(lx++, row + i, labels[i][j], lfg, VGA_COLOR_BLACK);
            vga_putchar_at(lx++, row + i, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            const char *val = (i == 3) ? uptbuf : values[i];
            for (int j = 0; val[j]; j++)
                vga_putchar_at(lx++, row + i, val[j], VGA_COLOR_WHITE, VGA_COLOR_BLACK);
        }

        int myrow = 8;
        app_separator(myrow);

        pci_device_t pci_devs[48];
        int pci_count = pci_scan_all(pci_devs, 48);

        myrow = 9;
        for (int x = 0; x < VGA_W; x++)
            vga_putchar_at(x, myrow, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
        const char *pci_title = " PCI Devices:";
        int ptx = 2;
        for (int i = 0; pci_title[i]; i++)
            vga_putchar_at(ptx+i, myrow, pci_title[i], RAINBOW_FG[5], VGA_COLOR_BLACK);

        int max_show = pci_count < 14 ? pci_count : 14;
        for (int i = 0; i < max_show; i++) {
            myrow = 10 + i;
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, myrow, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            write_hex_byte(myrow, 4, pci_devs[i].vendor_id >> 8);
            write_hex_byte(myrow, 6, pci_devs[i].vendor_id & 0xFF);
            vga_putchar_at(8, myrow, ':', VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
            write_hex_byte(myrow, 9, pci_devs[i].device_id >> 8);
            write_hex_byte(myrow, 11, pci_devs[i].device_id & 0xFF);
            vga_putchar_at(14, myrow, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            uint8_t cls = pci_devs[i].class_code;
            write_hex_byte(myrow, 15, cls);
        }

        app_separator(VGA_H - 2);
        app_hint(" [Esc]:exit ");

        int key = read_key();
        if (key == KEY_ESC || key == KEY_F10) break;
    }
}

static void run_about(void) {
    keyboard_reset_modifiers();
    keyboard_flush_buffer();
    serial_flush_buffers();
    for (;;) {
        vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
        vga_clear();
        app_header(" About NexOS ");

        const char *about_lines[] = {
            " NexOS v0.6 - Minimal x86 Kernel",
            "",
            " Boots via GRUB multiboot on real hardware and QEMU.",
            " Written in C and NASM assembly, freestanding.",
            "",
            " Features:",
        };
        const char *feats[] = {
            " GDT / IDT / PIC / PIT / ACPI",
            " PS/2 keyboard + serial (COM1)",
            " In-memory VFS with static pools",
            " Shell with 30+ Unix commands",
            " Desktop TUI with app grid and number-key launch",
            " Package Manager (.nx format, repos)",
            " APLA scripting language interpreter",
            " CPUID / RTC / PCI bus scan",
            " ATA PIO + FAT32 filesystem driver",
            " RTL8139 Ethernet NIC driver",
        };
        const char *built_with = " Built with: gcc, nasm, grub-mkrescue";
        int y = 2;
        for (int i = 0; i < 6; i++) {
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, y, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            uint8_t fg = (i == 0) ? RAINBOW_FG[0] : (i == 5 ? RAINBOW_FG[4] : VGA_COLOR_LIGHT_GREY);
            for (int j = 0; about_lines[i][j]; j++)
                vga_putchar_at(0 + j, y, about_lines[i][j], fg, VGA_COLOR_BLACK);
            y++;
        }

        app_separator(y++);

        for (int i = 0; i < 10; i++) {
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, y, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            vga_putchar_at(3, y, 0x10, RAINBOW_FG[(i+2)%12], VGA_COLOR_BLACK);
            for (int j = 0; feats[i][j]; j++)
                vga_putchar_at(5+j, y, feats[i][j], RAINBOW_FG[(i+2)%12], VGA_COLOR_BLACK);
            y++;
        }

        app_separator(y++);

        for (int x = 0; x < VGA_W; x++)
            vga_putchar_at(x, y, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
        for (int j = 0; built_with[j]; j++)
            vga_putchar_at(2+j, y, built_with[j], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);

        app_separator(VGA_H - 2);
        app_hint(" [Esc]:exit ");

        int key = read_key();
        if (key == KEY_ESC || key == KEY_F10) break;
    }
}

static void run_appstore(void) {
    keyboard_reset_modifiers();
    keyboard_flush_buffer();
    serial_flush_buffers();
    pending_key = -1;
    int sel = 0, scroll = 0, running = 1;
    char path_buf[128];
    int input_mode = 0;
    int input_pos = 0;

    while (running) {
        vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
        vga_clear();
        app_header(" NexOS App Store ");

        if (input_mode) {
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            const char *prompt = " Enter repo path: ";
            int px = 2;
            for (int i = 0; prompt[i]; i++)
                vga_putchar_at(px++, 2, prompt[i], VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
            path_buf[input_pos] = '\0';
            for (int i = 0; path_buf[i]; i++)
                vga_putchar_at(px++, 2, path_buf[i], VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            vga_putchar_at(px, 2, '_', VGA_COLOR_WHITE, VGA_COLOR_BLACK);

            app_separator(VGA_H - 2);
            app_hint(" [Enter]:confirm  [Esc]:cancel ");

            int key = read_key();
            if (key == '\n' || key == '\r') {
                if (input_pos > 0) {
                    path_buf[input_pos] = '\0';
                    char repo_path[128];
                    int ri = 0;
                    repo_path[ri++] = '/'; repo_path[ri++] = 'r'; repo_path[ri++] = 'e'; repo_path[ri++] = 'p';
                    repo_path[ri++] = 'o'; repo_path[ri++] = 's'; repo_path[ri++] = '/';
                    int pj = 0;
                    while (path_buf[pj] && ri < 124) repo_path[ri++] = path_buf[pj++];
                    repo_path[ri] = '\0';
                    if (vfs_mkdir(repo_path) == 0) {
                        for (int x = 0; x < VGA_W; x++)
                            vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
                        const char *ok = " Repository added.";
                        for (int i = 0; ok[i]; i++)
                            vga_putchar_at(2+i, 2, ok[i], VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
                        vga_flush();
                    } else {
                        for (int x = 0; x < VGA_W; x++)
                            vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
                        const char *fail = " Failed to add repository.";
                        for (int i = 0; fail[i]; i++)
                            vga_putchar_at(2+i, 2, fail[i], VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                        vga_flush();
                    }
                }
                input_mode = 0;
                input_pos = 0;
                sel = 0;
                scroll = 0;
                continue;
            } else if (key == KEY_ESC) {
                input_mode = 0;
                input_pos = 0;
            } else if (key == '\b' || key == 127) {
                if (input_pos > 0) input_pos--;
            } else if (key >= ' ' && key <= '~') {
                if (input_pos < 120) path_buf[input_pos++] = key;
            }
            continue;
        }

        nx_package_t pkgs[32];
        int pkg_count = pkg_scan_repos(pkgs, 32);

        if (pkg_count == 0) {
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            const char *none = " No packages found in repositories.";
            for (int i = 0; none[i]; i++)
                vga_putchar_at(2+i, 2, none[i], VGA_COLOR_LIGHT_BROWN, VGA_COLOR_BLACK);
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, 3, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            const char *hint = " Press N to add a repository.";
            for (int i = 0; hint[i]; i++)
                vga_putchar_at(2+i, 3, hint[i], VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        } else {
            for (int x = 0; x < VGA_W; x++)
                vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
            int hx = 3;
            const char *cols = "Name           Ver    Status      Description";
            for (int i = 0; cols[i]; i++)
                vga_putchar_at(hx+i, 2, cols[i], RAINBOW_FG[5], VGA_COLOR_BLACK);

            for (int i = scroll; i < pkg_count && i < scroll + 18; i++) {
                int line = 3 + i - scroll;
                int is_sel = (i == sel);
                uint8_t fg = is_sel ? VGA_COLOR_WHITE : VGA_COLOR_LIGHT_GREY;
                uint8_t bg = is_sel ? VGA_COLOR_DARK_GREY : VGA_COLOR_BLACK;

                for (int x = 0; x < VGA_W; x++)
                    vga_putchar_at(x, line, ' ', fg, bg);

                int xp = 2;
                for (int j = 0; pkgs[i].name[j] && j < 12; j++)
                    vga_putchar_at(xp++, line, pkgs[i].name[j], is_sel ? VGA_COLOR_WHITE : RAINBOW_FG[i % 12], bg);
                xp = 15;
                for (int j = 0; pkgs[i].version[j] && j < 7; j++)
                    vga_putchar_at(xp++, line, pkgs[i].version[j], VGA_COLOR_LIGHT_CYAN, bg);
                xp = 23;
                const char *status = pkgs[i].installed ? "[OK]" : "     ";
                uint8_t sf = pkgs[i].installed ? VGA_COLOR_LIGHT_GREEN : VGA_COLOR_DARK_GREY;
                for (int j = 0; status[j]; j++)
                    vga_putchar_at(xp++, line, status[j], sf, bg);
                xp = 28;
                for (int j = 0; pkgs[i].desc[j] && j < 50; j++)
                    vga_putchar_at(xp++, line, pkgs[i].desc[j], VGA_COLOR_LIGHT_GREY, bg);
            }
        }

        app_separator(VGA_H - 2);
        app_hint(" [Arrows]:nav  [Enter]:toggle  [N]:add repo  [Esc]:exit ");

        int key = read_key();

        if (key == KEY_UP && sel > 0) { sel--; if (sel < scroll) scroll = sel; }
        else if (key == KEY_DOWN && sel < pkg_count - 1) { sel++; if (sel >= scroll + 18) scroll = sel - 17; }
        else if ((key == '\n' || key == '\r') && pkg_count > 0 && sel < pkg_count) {
            if (pkgs[sel].installed) {
                if (pkg_remove(pkgs[sel].name) == 0) {
                    for (int x = 0; x < VGA_W; x++)
                        vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
                    const char *msg = " Removed:";
                    for (int i = 0; msg[i]; i++)
                        vga_putchar_at(2+i, 2, msg[i], VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
                    int nx = 11;
                    for (int j = 0; pkgs[sel].name[j]; j++)
                        vga_putchar_at(nx++, 2, pkgs[sel].name[j], VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
                    vga_flush();
                } else {
                    for (int x = 0; x < VGA_W; x++)
                        vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
                    const char *msg = " Remove failed:";
                    for (int i = 0; msg[i]; i++)
                        vga_putchar_at(2+i, 2, msg[i], VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                    int nx = 17;
                    for (int j = 0; pkgs[sel].name[j]; j++)
                        vga_putchar_at(nx++, 2, pkgs[sel].name[j], VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                    vga_flush();
                }
            } else {
                if (pkg_install(pkgs[sel].name) == 0) {
                    for (int x = 0; x < VGA_W; x++)
                        vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
                    const char *msg = " Installed:";
                    for (int i = 0; msg[i]; i++)
                        vga_putchar_at(2+i, 2, msg[i], VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
                    int nx = 12;
                    for (int j = 0; pkgs[sel].name[j]; j++)
                        vga_putchar_at(nx++, 2, pkgs[sel].name[j], VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
                    vga_flush();
                } else {
                    for (int x = 0; x < VGA_W; x++)
                        vga_putchar_at(x, 2, ' ', VGA_COLOR_WHITE, VGA_COLOR_BLACK);
                    const char *msg = " Install failed:";
                    for (int i = 0; msg[i]; i++)
                        vga_putchar_at(2+i, 2, msg[i], VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                    int nx = 16;
                    for (int j = 0; pkgs[sel].name[j]; j++)
                        vga_putchar_at(nx++, 2, pkgs[sel].name[j], VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                    vga_flush();
                }
            }
            {
                int pk = keyboard_poll();
                if (pk >= 0 && pk != '\n' && pk != '\r')
                    pending_key = pk;
            }
            continue;
        } else if (key == 'n' || key == 'N') {
            input_mode = 1;
            input_pos = 0;
            path_buf[0] = '\0';
        } else if (key == KEY_ESC || key == KEY_F10) {
            running = 0;
        }
    }
}

static int launch_selected(void) {
    if (selection < 0 || selection >= app_count) return 0;
    if (app_map[selection].is_builtin) {
        switch (app_map[selection].index) {
            case 0: run_files(); return 0;
            case 1: run_sysinfo(); return 0;
            case 2: run_about(); return 0;
            case 3: return 1;
            case 4: run_appstore(); return 0;
            case 5: acpi_reboot(); return 0;
            case 6: asm volatile("cli; hlt"); return 0;
        }
    } else {
        const char *an = app_names[selection];
        char pkg_path[128];
        int pi = 0;
        pkg_path[pi++] = '/'; pkg_path[pi++] = 'a'; pkg_path[pi++] = 'p'; pkg_path[pi++] = 'p'; pkg_path[pi++] = 's'; pkg_path[pi++] = '/';
        int j = 0;
        while (an[j] && pi < 116) pkg_path[pi++] = an[j++];
        pkg_path[pi++] = '/'; pkg_path[pi++] = 'p'; pkg_path[pi++] = 'a'; pkg_path[pi++] = 'c'; pkg_path[pi++] = 'k';
        pkg_path[pi++] = 'a'; pkg_path[pi++] = 'g'; pkg_path[pi++] = 'e'; pkg_path[pi++] = '.'; pkg_path[pi++] = 'n'; pkg_path[pi++] = 'x';
        pkg_path[pi] = '\0';

        inode_t *pkg_file = vfs_resolve(pkg_path);
        if (pkg_file && pkg_file->type == VFS_FILE) {
            nx_package_t pkg;
            if (parse_nx(pkg_file, &pkg) == 0) {
                if (strncmp(pkg.entry, "apla:", 5) == 0) {
                    apla_run(an);
                    keyboard_reset_modifiers();
                    while (keyboard_poll() >= 0);
                    return 0;
                }
                if (strncmp(pkg.entry, "apldr:", 6) == 0) {
                    apldr_run(an);
                    keyboard_reset_modifiers();
                    while (keyboard_poll() >= 0);
                    return 0;
                }
            }
        }
        vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
        vga_clear();
        vga_writestring("\n  Launching: ");
        vga_writestring(an);
        vga_writestring("\n\n  [Package installed from App Store]\n\n  Press any key to return...");
        read_key();
    }
    return 0;
}

void desktop_run(void) {
    int running = 1;
    int key;
    uint32_t last_tick = 0;
    int apps_per_row = 7;
    int selection_changed = 1;

    keyboard_reset_modifiers();
    selection = 0;
    draw_desktop();

    while (running) {
        int update_clock = (tick_count - last_tick >= 100);
        if (update_clock) {
            last_tick = tick_count;
            draw_title_bar();
        }

        key = keyboard_poll();
        if (key < 0) {
            int ser = serial_readchar();
            if (ser > 0) key = ser;
        }

        if (key >= 0) {
            if (key == KEY_UP) {
                if (selection >= apps_per_row) { selection -= apps_per_row; selection_changed = 1; }
            } else if (key == KEY_DOWN) {
                int next = selection + apps_per_row;
                if (next < app_count) { selection = next; selection_changed = 1; }
            } else if (key == KEY_LEFT) {
                if (selection > 0) { selection--; selection_changed = 1; }
            } else if (key == KEY_RIGHT) {
                if (selection < app_count - 1) { selection++; selection_changed = 1; }
            } else if (key >= '1' && key <= '9') {
                int idx = key - '1';
                if (idx < app_count) {
                    selection = idx;
                    if (launch_selected()) { running = 0; continue; }
                    selection_changed = 2;
                }
            } else if (key == '\n' || key == '\r') {
                if (launch_selected()) { running = 0; continue; }
                selection_changed = 2;
            } else if (key == KEY_ESC || key == KEY_F10) {
                running = 0;
            } else if (key == KEY_HOME) {
                if (selection != 0) { selection = 0; selection_changed = 1; }
            } else if (key == KEY_END) {
                if (selection != app_count - 1) { selection = app_count - 1; selection_changed = 1; }
            } else if (key == KEY_F1) {
                vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BROWN));
                vga_clear();
                vga_writestring("\n  NexOS Desktop Help\n");
                vga_writestring("  =================\n\n");
                vga_writestring("  Arrows    - move between apps\n");
                vga_writestring("  1-9       - quick launch app\n");
                vga_writestring("  Enter     - launch app\n");
                vga_writestring("  Home/End  - first/last app\n");
                vga_writestring("  F1        - this help\n");
                vga_writestring("  F10/Esc   - exit to shell\n\n");
                vga_writestring("  Installed apps:\n");
                for (int i = 0; i < app_count; i++) {
                    vga_writestring("    ");
                    vga_putchar('1' + i);
                    vga_writestring(": ");
                    vga_writestring(app_names[i]);
                    vga_putchar('\n');
                }
                vga_writestring("\n  Press any key to return...");
                read_key();
                draw_desktop();
                selection_changed = 0;
            }

            if (running && selection_changed == 2) {
                rebuild_app_list();
                draw_desktop();
                selection_changed = 0;
            } else if (running && selection_changed == 1) {
                draw_app_grid();
                draw_taskbar();
                draw_hint_bar();
                vga_flush();
                selection_changed = 0;
            } else if (update_clock && running) {
                vga_flush();
            }
            continue;
        }

        if (!running) break;
        vga_flush();
        asm volatile("hlt");
    }

    vga_clear();
}

