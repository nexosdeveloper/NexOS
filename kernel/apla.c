#include "include/apla.h"
#include "include/vga.h"
#include "include/keyboard.h"
#include "include/serial.h"
#include "include/vfs.h"
#include "include/port.h"

#define MAX_LINES   256
#define MAX_VARS    32
#define MAX_LABELS  32
#define VAR_NAMELEN 16
#define VAR_VALLEN  32
#define LINE_LEN    128

typedef struct {
    char name[VAR_NAMELEN];
    char val[VAR_VALLEN];
} apla_var_t;

static apla_var_t vars[MAX_VARS];
static int var_count;

static int cx, cy;

#define MAX_SERVICES 16
static struct {
    char name[32];
    int registered;
} services[MAX_SERVICES];

static int service_register(const char *name) {
    for (int i = 0; i < MAX_SERVICES; i++) {
        if (!services[i].registered) {
            int j = 0;
            while (name[j] && j < 31) { services[i].name[j] = name[j]; j++; }
            services[i].name[j] = '\0';
            services[i].registered = 1;
            return 0;
        }
    }
    return -1;
}

static int strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int is_digit(char c) { return c >= '0' && c <= '9'; }

static int atoi(const char *s) {
    int n = 0, sign = 1;
    if (*s == '-') { sign = -1; s++; }
    while (is_digit(*s)) { n = n * 10 + (*s - '0'); s++; }
    return n * sign;
}

static void itoa(int n, char *buf) {
    char tmp[16];
    int i = 0, sign = 0;
    if (n < 0) { sign = 1; n = -n; }
    do { tmp[i++] = '0' + (n % 10); n /= 10; } while (n);
    int j = 0;
    if (sign) buf[j++] = '-';
    while (i > 0) buf[j++] = tmp[--i];
    buf[j] = '\0';
}

static int var_find(const char *name) {
    for (int i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0) return i;
    return -1;
}

static char *var_get(const char *name) {
    int i = var_find(name);
    return (i >= 0) ? vars[i].val : 0;
}

static void var_set(const char *name, const char *val) {
    int i = var_find(name);
    if (i < 0 && var_count < MAX_VARS) {
        i = var_count++;
        int j = 0;
        while (name[j] && j < VAR_NAMELEN - 1) { vars[i].name[j] = name[j]; j++; }
        vars[i].name[j] = '\0';
    }
    if (i >= 0) {
        int j = 0;
        while (val[j] && j < VAR_VALLEN - 1) { vars[i].val[j] = val[j]; j++; }
        vars[i].val[j] = '\0';
    }
}

static void scroll(void) {
    uint16_t *vga = (uint16_t *)0xB8000;
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 80; x++)
            vga[y * 80 + x] = vga[(y + 1) * 80 + x];
    for (int x = 0; x < 80; x++)
        vga[24 * 80 + x] = 0x0720;
    if (cy > 0) cy--;
}

static void apla_putchar(char c) {
    uint16_t *vga = (uint16_t *)0xB8000;
    if (c == '\n') {
        cy++;
        cx = 0;
        if (cy >= 25) scroll();
        return;
    }
    if (c == '\r') return;
    if (cx >= 80) { cx = 0; cy++; if (cy >= 25) scroll(); }
    vga[cy * 80 + cx] = 0x0F00 | (unsigned char)c;
    cx++;
}

static void apla_print(const char *s) {
    for (int i = 0; s[i]; i++) apla_putchar(s[i]);
}

static void apla_clear(void) {
    cx = 0; cy = 2;
    vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLUE));
    vga_clear();
    vga_flush();
    apla_print("  APLA - Application Language Runtime\n");
    apla_print("  ===================================\n\n");
    vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
}

static void read_line(char *buf, int max) {
    int pos = 0;
    while (1) {
        int c = keyboard_poll();
        if (c < 0) { c = serial_readchar(); if (c <= 0) { vga_flush(); asm volatile("hlt"); continue; } }
        if (c == '\n' || c == '\r') {
            buf[pos] = '\0';
            apla_putchar('\n');
            return;
        }
        if ((c == '\b' || c == 127) && pos > 0) {
            pos--;
            if (cx > 0) cx--;
            apla_putchar(' ');
            if (cx > 0) cx--;
        } else if (c >= ' ' && c <= '~' && pos < max - 1) {
            buf[pos++] = (char)c;
            apla_putchar((char)c);
        }
    }
}

static void strip(char *s) {
    int i = 0, j = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    while (s[i]) s[j++] = s[i++];
    s[j] = '\0';
    while (j > 0 && (s[j - 1] == ' ' || s[j - 1] == '\t')) s[--j] = '\0';
}

static int starts_with(const char *s, const char *prefix) {
    while (*prefix) { if (*s != *prefix) return 0; s++; prefix++; }
    return 1;
}

static int is_white(char c) { return c == ' ' || c == '\t'; }

static char *skip_ws(char *s) {
    while (is_white(*s)) s++;
    return s;
}

static int eval_val(const char *s) {
    if (is_digit(s[0]) || (s[0] == '-' && is_digit(s[1])))
        return atoi(s);
    char *v = var_get(s);
    if (v) return atoi(v);
    return 0;
}

static void apla_run_internal(const char *package_name, int is_driver) {
    char path[128];
    int pi = 0;
    path[pi++] = '/'; path[pi++] = 'a'; path[pi++] = 'p'; path[pi++] = 'p'; path[pi++] = 's'; path[pi++] = '/';
    int j = 0;
    while (package_name[j] && pi < 116) path[pi++] = package_name[j++];
    path[pi++] = '/'; path[pi++] = 'p'; path[pi++] = 'a'; path[pi++] = 'c'; path[pi++] = 'k';
    path[pi++] = 'a'; path[pi++] = 'g'; path[pi++] = 'e'; path[pi++] = '.'; path[pi++] = 'n'; path[pi++] = 'x';
    path[pi] = '\0';

    inode_t *file = vfs_resolve(path);
    if (!file || file->type != VFS_FILE) {
        apla_clear();
        apla_print("Error: package not found\n");
        apla_print("\nPress any key...");
        keyboard_poll();
        serial_readchar();
        return;
    }

    const char *data = vfs_read(file);
    if (!data) {
        apla_clear();
        apla_print("Error: empty package\n");
        apla_print("\nPress any key...");
        keyboard_poll();
        serial_readchar();
        return;
    }

    char code_buf[4096];
    int code_len = 0;
    int in_code = 0;

    for (int i = 0; data[i] && code_len < 4090; i++) {
        if (!in_code) {
            if (data[i] == '-' && data[i + 1] == '-' && data[i + 2] == '-') {
                in_code = 1;
                i += 2;
                code_buf[code_len++] = '\n';
            }
            continue;
        }
        code_buf[code_len++] = data[i];
    }
    code_buf[code_len] = '\0';

    cx = 0; cy = 2;
    vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLUE));
    vga_clear();
    vga_flush();
    if (is_driver) {
        apla_print("  APLAdr - Low-Level Runtime\n");
    } else {
        apla_print("  APLA - Application Language Runtime\n");
    }
    apla_print("  ===================================\n\n");
    vga_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));

    char *lines[MAX_LINES];
    int line_count = 0;
    char *save = code_buf;
    int in_line = 0;

    for (int i = 0; code_buf[i] && line_count < MAX_LINES; i++) {
        if (!in_line) {
            in_line = 1;
            save = &code_buf[i];
        }
        if (code_buf[i] == '\n') {
            code_buf[i] = '\0';
            strip(save);
            if (save[0] != '\0' && save[0] != '#')
                lines[line_count++] = save;
            in_line = 0;
        }
    }
    if (in_line && line_count < MAX_LINES) {
        strip(save);
        if (save[0] != '\0' && save[0] != '#')
            lines[line_count++] = save;
    }

    var_count = 0;

    for (int i = 0; i < line_count; i++) {
        char *line = lines[i];
        if (!line) continue;
        strip(line);
        if (starts_with(line, "export APLA") && (line[11] == '\0' || line[11] == ' ' || line[11] == '#')) {
            lines[i] = 0;
            break;
        }
        if (starts_with(line, "APLAdr") && (line[6] == '\0' || line[6] == ' ' || line[6] == '#')) {
            is_driver = 1;
            lines[i] = 0;
            break;
        }
        if (line[0] != ':') break;
    }

    if (is_driver) {
        int found_start = 0;
        for (int i = 0; i < line_count; i++) {
            if (lines[i] && lines[i][0] == ':') {
                char *ln = lines[i] + 1;
                strip(ln);
                if (strcmp(ln, "start.service") == 0) {
                    found_start = 1;
                    break;
                }
            }
        }
        if (!found_start) {
            apla_print("Warning: no :start.service label\n");
        }
    }

    for (int i = 0; i < line_count; i++) {
        char *line = lines[i];
        if (!line || line[0] == ':') continue;
        strip(line);
    }

    int running = 1;
    int pc = 0;

    while (running && pc < line_count) {
        char *line = lines[pc];
        if (!line || line[0] == '\0' || line[0] == '#') { pc++; continue; }
        if (line[0] == ':') { pc++; continue; }

        char *rest = skip_ws(line);

        if (starts_with(rest, "end")) {
            running = 0;
        } else if (starts_with(rest, "print ")) {
            char *arg = rest + 6;
            if (*arg == '"') {
                arg++;
                for (; *arg && *arg != '"'; arg++) apla_putchar(*arg);
            } else {
                char *v = var_get(arg);
                if (v) apla_print(v);
            }
            apla_print("\n");
        } else if (starts_with(rest, "input ")) {
            char *vname = rest + 6;
            char buf[32];
            apla_print("  ");
            read_line(buf, 32);
            var_set(vname, buf);
        } else if (starts_with(rest, "if ")) {
            char *cond = rest + 3;
            char vname[VAR_NAMELEN];
            int vi = 0;
            while (*cond && !is_white(*cond) && vi < VAR_NAMELEN - 1) vname[vi++] = *cond++;
            vname[vi] = '\0';
            cond = skip_ws(cond);
            char op = *cond;
            cond = skip_ws(cond + 1);
            int cond_true = 0;
            int v = eval_val(vname);
            int target = eval_val(cond);

            if (op == '=') cond_true = (v == target);
            else if (op == '>') cond_true = (v > target);
            else if (op == '<') cond_true = (v < target);

            if (!cond_true) {
                pc += 2;
                continue;
            } else {
                pc++;
                continue;
            }
        } else if (starts_with(rest, "goto ")) {
            char *label = skip_ws(rest + 5);
            int found = 0;
            for (int i = 0; i < line_count; i++) {
                if (lines[i][0] == ':') {
                    char *ln = lines[i] + 1;
                    strip(ln);
                    if (strcmp(ln, label) == 0) { pc = i + 1; found = 1; break; }
                }
            }
            if (!found) {
                apla_print("Error: label not found: ");
                apla_print(label);
                apla_print("\n");
                running = 0;
            }
        } else if (starts_with(rest, "var ")) {
            char *decl = rest + 4;
            char vname[VAR_NAMELEN];
            int vi = 0;
            while (*decl && !is_white(*decl) && *decl != '=' && vi < VAR_NAMELEN - 1) vname[vi++] = *decl++;
            vname[vi] = '\0';
            decl = skip_ws(decl);
            if (*decl == '=') {
                decl = skip_ws(decl + 1);
                var_set(vname, decl);
            } else {
                var_set(vname, "0");
            }
        } else if (starts_with(rest, "set ")) {
            char *asgn = rest + 4;
            char vname[VAR_NAMELEN];
            int vi = 0;
            while (*asgn && !is_white(*asgn) && *asgn != '=' && vi < VAR_NAMELEN - 1) vname[vi++] = *asgn++;
            vname[vi] = '\0';
            asgn = skip_ws(asgn);
            if (*asgn == '=') {
                asgn = skip_ws(asgn + 1);
                char op = 0;
                int j;
                for (j = 0; asgn[j]; j++) {
                    if (asgn[j] == '+' || asgn[j] == '-' || asgn[j] == '*' || asgn[j] == '/' ||
                        asgn[j] == '&' || asgn[j] == '|' || asgn[j] == '^') {
                        op = asgn[j];
                        break;
                    }
                }
                if (op) {
                    char left[16], right[16];
                    int li = 0, ri = 0;
                    for (int k = 0; k < j && k < 15; k++) left[li++] = asgn[k];
                    left[li] = '\0';
                    for (int k = j + 1; asgn[k] && k < 15 + j; k++) right[ri++] = asgn[k];
                    right[ri] = '\0';
                    int a = eval_val(left);
                    int b = eval_val(right);
                    int result = 0;
                    if (op == '+') result = a + b;
                    else if (op == '-') result = a - b;
                    else if (op == '*') result = a * b;
                    else if (op == '/' && b != 0) result = a / b;
                    else if (op == '&') result = a & b;
                    else if (op == '|') result = a | b;
                    else if (op == '^') result = a ^ b;
                    char buf[16];
                    itoa(result, buf);
                    var_set(vname, buf);
                } else {
                    var_set(vname, asgn);
                }
            }
        } else if (starts_with(rest, "outb ")) {
            char *a = rest + 5;
            char port_s[16], val_s[16];
            int pi = 0;
            while (*a && *a != ',' && pi < 15) port_s[pi++] = *a++;
            port_s[pi] = '\0';
            if (*a == ',') a = skip_ws(a + 1);
            pi = 0;
            while (*a && pi < 15) val_s[pi++] = *a++;
            val_s[pi] = '\0';
            outb((uint16_t)eval_val(port_s), (uint8_t)(eval_val(val_s) & 0xFF));
        } else if (starts_with(rest, "inb ")) {
            char *a = rest + 4;
            char port_s[16], var_s[16];
            int pi = 0;
            while (*a && *a != ',' && pi < 15) port_s[pi++] = *a++;
            port_s[pi] = '\0';
            if (*a == ',') a = skip_ws(a + 1);
            pi = 0;
            while (*a && pi < 15) var_s[pi++] = *a++;
            var_s[pi] = '\0';
            uint8_t val = inb((uint16_t)eval_val(port_s));
            char buf[16];
            itoa((int)val, buf);
            var_set(var_s, buf);
        } else if (starts_with(rest, "outw ")) {
            char *a = rest + 5;
            char port_s[16], val_s[16];
            int pi = 0;
            while (*a && *a != ',' && pi < 15) port_s[pi++] = *a++;
            port_s[pi] = '\0';
            if (*a == ',') a = skip_ws(a + 1);
            pi = 0;
            while (*a && pi < 15) val_s[pi++] = *a++;
            val_s[pi] = '\0';
            outw((uint16_t)eval_val(port_s), (uint16_t)(eval_val(val_s) & 0xFFFF));
        } else if (starts_with(rest, "inw ")) {
            char *a = rest + 4;
            char port_s[16], var_s[16];
            int pi = 0;
            while (*a && *a != ',' && pi < 15) port_s[pi++] = *a++;
            port_s[pi] = '\0';
            if (*a == ',') a = skip_ws(a + 1);
            pi = 0;
            while (*a && pi < 15) var_s[pi++] = *a++;
            var_s[pi] = '\0';
            uint16_t val = inw((uint16_t)eval_val(port_s));
            char buf[16];
            itoa((int)val, buf);
            var_set(var_s, buf);
        } else if (starts_with(rest, "background.service")) {
            char *a = skip_ws(rest + 19);
            if (*a == '(') {
                a++;
                char name[32];
                int ni = 0;
                while (*a && *a != ')' && ni < 31) name[ni++] = *a++;
                name[ni] = '\0';
                if (service_register(name) == 0) {
                    apla_print("Service registered: ");
                    apla_print(name);
                    apla_print("\n");
                } else {
                    apla_print("Error: service table full\n");
                }
            }
        }

        pc++;
    }

    apla_print("\n--- Program ended ---\n");
    apla_print("Press any key to return...");
    while (keyboard_poll() < 0 && serial_readchar() <= 0) { vga_flush(); asm volatile("hlt"); }
}

void apla_run(const char *package_name) {
    apla_run_internal(package_name, 0);
}

void apldr_run(const char *package_name) {
    apla_run_internal(package_name, 1);
}
