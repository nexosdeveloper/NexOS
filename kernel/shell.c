#include "include/shell.h"
#include "include/vga.h"
#include "include/serial.h"
#include "include/keyboard.h"
#include "include/port.h"
#include "include/cpuid.h"
#include "include/rtc.h"
#include "include/pci.h"
#include "include/acpi.h"
#include "include/vfs.h"
#include "include/desktop.h"
#include "include/disk.h"
#include "include/rtl8139.h"
#include "include/pkg.h"
#include "include/wifi.h"

static wifi_state_t wifi_global;

extern volatile uint32_t tick_count;

static inode_t *cwd;

#define MAX_CMD_LEN 256
#define MAX_ARGS 16
#define PROMPT "nexos> "

static int strcmp(const char *a, const char *b);
static int strncmp(const char *a, const char *b, int n);

static char cmd_buf[MAX_CMD_LEN];
static int cmd_pos = 0;

static void shell_putchar(char c) {
    vga_putchar(c);
    serial_putchar(c);
}

static void shell_writestring(const char *s) {
    vga_writestring(s);
    serial_writestring(s);
}

static void get_cwd_path(char *buf, int size);

static void resolve_path(char *abs, int size, const char *path) {
    if (path[0] == '/') {
        int i = 0;
        while (path[i] && i < size - 1) { abs[i] = path[i]; i++; }
        abs[i] = '\0';
        return;
    }
    char cwd_buf[128];
    get_cwd_path(cwd_buf, sizeof(cwd_buf));
    int i = 0;
    while (cwd_buf[i] && i < size - 2) { abs[i] = cwd_buf[i]; i++; }
    if (i > 0 && abs[i - 1] != '/') abs[i++] = '/';
    int j = 0;
    while (path[j] && i < size - 2) { abs[i++] = path[j++]; }
    abs[i] = '\0';
}

static void get_cwd_path(char *buf, int size) {
    if (!cwd || cwd == vfs_get_root()) {
        buf[0] = '/';
        buf[1] = '\0';
        return;
    }

    char stack[64][MAX_NAME];
    int depth = 0;
    inode_t *n = cwd;

    while (n && n != vfs_get_root()) {
        int i = 0;
        while (n->name[i] && i < MAX_NAME - 1) {
            stack[depth][i] = n->name[i];
            i++;
        }
        stack[depth][i] = '\0';
        depth++;
        n = n->parent;
    }

    int pos = 0;
    for (int i = depth - 1; i >= 0; i--) {
        if (pos < size - 1) buf[pos++] = '/';
        for (int j = 0; stack[i][j] && pos < size - 1; j++) {
            buf[pos++] = stack[i][j];
        }
    }
    if (pos == 0 && size > 0) { buf[0] = '/'; pos = 1; }
    buf[pos] = '\0';
}

static void print_prompt(void) {
    char path[128];
    get_cwd_path(path, sizeof(path));
    shell_writestring(path);
    shell_writestring("> ");
}

static void cmd_help(void) {
    shell_writestring("\nNexOS v0.6 Commands:\n");
    shell_writestring("  help     - show this help\n");
    shell_writestring("  clear    - clear screen\n");
    shell_writestring("  echo     - print text or write to file (> / >>)\n");
    shell_writestring("  uptime   - show system uptime\n");
    shell_writestring("  version  - show kernel version\n");
    shell_writestring("  cpuinfo  - show CPU information\n");
    shell_writestring("  pci      - scan PCI bus\n");
    shell_writestring("  wifi     - detect/init/scan/connect WiFi\n");
    shell_writestring("  date     - show RTC date/time\n");
    shell_writestring("  ls       - list directory\n");
    shell_writestring("  cd       - change directory\n");
    shell_writestring("  pwd      - print working directory\n");
    shell_writestring("  mkdir    - create directory\n");
    shell_writestring("  touch    - create file\n");
    shell_writestring("  cat      - show file content\n");
    shell_writestring("  wc       - count lines, words, chars\n");
    shell_writestring("  head     - show first 10 lines\n");
    shell_writestring("  hexdump  - hex dump of file\n");
    shell_writestring("  cp       - copy file\n");
    shell_writestring("  mv       - move/rename file\n");
    shell_writestring("  rm       - remove file/directory\n");
    shell_writestring("  edit     - text editor (Ctrl+Q quit, Ctrl+S save, arrows)\n");
    shell_writestring("  whoami   - print current user\n");
    shell_writestring("  hostname - print hostname\n");
    shell_writestring("  uname    - print kernel info\n");
    shell_writestring("  id       - print user/group id\n");
    shell_writestring("  cal      - show calendar\n");
    shell_writestring("  true     - do nothing, exit 0\n");
    shell_writestring("  false    - do nothing, exit 1\n");
    shell_writestring("  yes      - print y forever\n");
    shell_writestring("  desktop  - graphical desktop interface\n");
    shell_writestring("  disk     - disk commands (mount, ls, cat, info)\n");
    shell_writestring("  pkg      - package manager (list, install, remove, add-repo)\n");
    shell_writestring("  net      - show network info\n");
    shell_writestring("  reboot   - reboot system\n");
    shell_writestring("  shutdown - halt system\n");
    shell_putchar('\n');
}

static void cmd_clear(void) {
    vga_clear();
}

static void cmd_echo(char *args) {
    if (args[0] == '\0') {
        shell_putchar('\n');
        return;
    }

    int i = 0, redir_pos = -1, append = 0;
    while (args[i]) {
        if (args[i] == '>' && args[i + 1] == '>') { redir_pos = i; append = 1; break; }
        if (args[i] == '>' && (args[i + 1] == ' ' || args[i + 1] == '\0')) { redir_pos = i; break; }
        i++;
    }

    if (redir_pos >= 0) {
        int r = redir_pos;
        while (r > 0 && args[r - 1] == ' ') r--;
        args[r] = '\0';

        int file_start = redir_pos + (append ? 2 : 1);
        while (args[file_start] == ' ') file_start++;

        char abs[MAX_PATH];
        resolve_path(abs, MAX_PATH, args + file_start);
        inode_t *file = vfs_resolve(abs);
        if (!file) {
            vfs_touch(abs);
            file = vfs_resolve(abs);
        }
        if (file && file->type == VFS_FILE) {
            if (!append) file->size = 0;
            vfs_write(file, args, r);
        } else {
            shell_writestring("\necho: cannot write to file\n");
        }
        return;
    }

    shell_putchar(' ');
    shell_writestring(args);
    shell_putchar('\n');
}

static void cmd_uptime(void) {
    uint32_t ticks = tick_count;
    uint32_t seconds = ticks / 100;
    uint32_t minutes = seconds / 60;
    uint32_t hours = minutes / 60;
    seconds %= 60;
    minutes %= 60;

    shell_writestring("\nuptime: ");
    char buf[32];

    if (hours > 0) {
        int n = hours;
        char *p = buf + 20;
        *p = 0;
        do { *--p = '0' + (n % 10); n /= 10; } while (n);
        shell_writestring(p);
        shell_putchar('h');
    }

    {
        int n = minutes;
        char *p = buf + 20;
        *p = 0;
        do { *--p = '0' + (n % 10); n /= 10; } while (n);
        shell_writestring(p);
        shell_putchar('m');
    }

    {
        int n = seconds;
        char *p = buf + 20;
        *p = 0;
        do { *--p = '0' + (n % 10); n /= 10; } while (n);
        shell_writestring(p);
        shell_putchar('s');
    }

    shell_putchar('\n');
}

static void cmd_version(void) {
    shell_writestring("\nNexOS v0.6\n");
    shell_writestring("Minimal x86 kernel\n");
    shell_writestring("Built with GCC " __DATE__ " " __TIME__ "\n");
    shell_putchar('\n');
}

static void cmd_reboot(void) {
    shell_writestring("\nrebooting...\n");
    acpi_reboot();
}

static void cmd_shutdown(void) {
    shell_writestring("\nshutdown...\n");
    asm volatile("cli; hlt");
}

static void int_to_str(int n, char *buf) {
    char tmp[12];
    int i = 0;
    if (n == 0) { buf[0] = '0'; buf[1] = '\0'; return; }
    while (n > 0) { tmp[i++] = '0' + (n % 10); n /= 10; }
    int j = 0;
    while (i > 0) buf[j++] = tmp[--i];
    buf[j] = '\0';
}

static void hex_to_str(int n, char *buf) {
    const char *dig = "0123456789ABCDEF";
    int started = 0;
    int bi = 0;
    for (int s = 28; s >= 0; s -= 4) {
        int d = (n >> s) & 0xF;
        if (d || started || s == 0) {
            started = 1;
            buf[bi++] = dig[d];
        }
    }
    buf[bi] = '\0';
}

static void cmd_cpuinfo(void) {
    if (!cpuid_supported()) {
        shell_writestring("\nCPUID not supported\n\n");
        return;
    }
    char vendor[16];
    char brand[64];

    cpuid_get_vendor(vendor, sizeof(vendor));
    shell_writestring("\nCPU Vendor: ");
    shell_writestring(vendor);
    shell_putchar('\n');

    cpuid_get_brand(brand, sizeof(brand));
    if (brand[0]) {
        shell_writestring("CPU Model:  ");
        shell_writestring(brand);
        shell_putchar('\n');
    }
    shell_putchar('\n');
}

static void cmd_pci(void) {
    pci_device_t devices[64];
    int count = pci_scan_all(devices, 64);

    if (count == 0) {
        shell_writestring("\nNo PCI devices found\n\n");
        return;
    }

    shell_writestring("\nPCI Devices:\n");
    for (int i = 0; i < count; i++) {
        char buf[16];
        shell_writestring("  ");
        int_to_str(devices[i].bus, buf);
        shell_writestring(buf);
        shell_putchar(':');
        int_to_str(devices[i].device, buf);
        shell_writestring(buf);
        shell_putchar('.');
        int_to_str(devices[i].func, buf);
        shell_writestring(buf);

        shell_writestring("  ");
        shell_writestring(pci_vendor_name(devices[i].vendor_id));
        shell_writestring(" ");
        shell_writestring(pci_class_name(devices[i].class_code, devices[i].subclass));
        shell_writestring(" (");
        hex_to_str(devices[i].vendor_id, buf);
        shell_writestring(buf);
        shell_writestring(":");
        hex_to_str(devices[i].device_id, buf);
        shell_writestring(buf);
        shell_putchar(')');
        if (pci_is_wifi(devices[i].class_code, devices[i].subclass))
            shell_writestring(" [WiFi]");
        shell_putchar('\n');
    }
    shell_putchar('\n');
}

static void cmd_wifi(char *args) {
    char buf[16];

    if (args[0] == '\0' || strcmp(args, "detect") == 0) {
        pci_device_t devices[64];
        int count = pci_scan_all(devices, 64);
        int found = 0;
        shell_writestring("\nScanning for WiFi adapters...\n");
        for (int i = 0; i < count; i++) {
            if (pci_is_wifi(devices[i].class_code, devices[i].subclass)) {
                shell_writestring("  ");
                shell_writestring(pci_vendor_name(devices[i].vendor_id));
                shell_writestring(" ");
                hex_to_str(devices[i].vendor_id, buf);
                shell_writestring(buf);
                shell_writestring(":");
                hex_to_str(devices[i].device_id, buf);
                shell_writestring(buf);
                shell_writestring(" at ");
                int_to_str(devices[i].bus, buf);
                shell_writestring(buf);
                shell_putchar(':');
                int_to_str(devices[i].device, buf);
                shell_writestring(buf);
                shell_putchar('.');
                int_to_str(devices[i].func, buf);
                shell_writestring(buf);
                shell_putchar('\n');
                found = 1;
            }
        }
        if (!found)
            shell_writestring("  No WiFi controller found\n");
        shell_putchar('\n');
        return;
    }

    if (strcmp(args, "init") == 0) {
        wifi_init(&wifi_global);
        shell_writestring("\nWiFi stack initialized\n\n");
        return;
    }

    if (strcmp(args, "scan") == 0) {
        wifi_scan(&wifi_global, 0, 0);
        shell_writestring("\nScanning...\n");
        shell_writestring("  Use 'wifi status' to see results\n\n");
        return;
    }

    if (strcmp(args, "status") == 0) {
        shell_writestring("\nWiFi Status:\n");
        shell_writestring("  State: ");
        shell_writestring(wifi_state_name(wifi_global.state));
        shell_putchar('\n');
        shell_writestring("  APs found: ");
        int_to_str(wifi_global.ap_count, buf);
        shell_writestring(buf);
        shell_putchar('\n');
        for (int i = 0; i < wifi_global.ap_count; i++) {
            shell_writestring("    ");
            int_to_str(i, buf);
            shell_writestring(buf);
            shell_writestring(". ");
            shell_writestring(wifi_global.aps[i].ssid);
            shell_writestring(" (ch ");
            int_to_str(wifi_global.aps[i].channel, buf);
            shell_writestring(buf);
            shell_writestring(") ");

            const char *auth;
            if (wifi_global.aps[i].auth == WIFI_CIPHER_NONE) auth = "OPEN";
            else if (wifi_global.aps[i].auth == WIFI_CIPHER_WEP) auth = "WEP";
            else if (wifi_global.aps[i].auth == WIFI_CIPHER_CCMP) auth = "WPA2";
            else auth = "?";
            shell_writestring(auth);

            char mac_str[18];
            int m = 0;
            const char *hex = "0123456789ABCDEF";
            for (int b = 0; b < 6; b++) {
                if (b) mac_str[m++] = ':';
                mac_str[m++] = hex[(wifi_global.aps[i].bssid[b] >> 4) & 0xF];
                mac_str[m++] = hex[wifi_global.aps[i].bssid[b] & 0xF];
            }
            mac_str[m] = '\0';
            shell_writestring(" ");
            shell_writestring(mac_str);
            shell_putchar('\n');
        }
        shell_putchar('\n');
        return;
    }

    if (strncmp(args, "connect", 7) == 0) {
        int idx = 0;
        int j = 7;
        while (args[j] == ' ') j++;
        while (args[j] >= '0' && args[j] <= '9') {
            idx = idx * 10 + (args[j] - '0');
            j++;
        }
        if (idx >= 0 && idx < wifi_global.ap_count) {
            wifi_connect(&wifi_global, idx);
            shell_writestring("\nConnecting to ");
            shell_writestring(wifi_global.aps[idx].ssid);
            shell_writestring("...\n\n");
        } else {
            shell_writestring("\nInvalid AP index\n\n");
        }
        return;
    }

    shell_writestring("\nUsage: wifi <detect|init|scan|status|connect <n>>\n\n");
}

static void cmd_date(void) {
    rtc_time_t t;
    rtc_read(&t);
    shell_writestring("\n");

    char buf[16];
    int_to_str(t.year, buf);
    shell_writestring(buf);
    shell_putchar('-');
    if (t.month < 10) shell_putchar('0');
    int_to_str(t.month, buf);
    shell_writestring(buf);
    shell_putchar('-');
    if (t.day < 10) shell_putchar('0');
    int_to_str(t.day, buf);
    shell_writestring(buf);
    shell_putchar(' ');
    if (t.hour < 10) shell_putchar('0');
    int_to_str(t.hour, buf);
    shell_writestring(buf);
    shell_putchar(':');
    if (t.minute < 10) shell_putchar('0');
    int_to_str(t.minute, buf);
    shell_writestring(buf);
    shell_putchar(':');
    if (t.second < 10) shell_putchar('0');
    int_to_str(t.second, buf);
    shell_writestring(buf);
    shell_writestring("\n\n");
}

static int ends_with_slash(const char *s) {
    int i = 0;
    while (s[i]) i++;
    return i > 0 && s[i - 1] == '/';
}

static void strip_trailing_slash(char *buf, const char *s, int size) {
    int i = 0;
    while (s[i] && i < size - 1) { buf[i] = s[i]; i++; }
    while (i > 1 && buf[i - 1] == '/') i--;
    buf[i] = '\0';
}

static void cmd_ls(char *args) {
    inode_t *dir = cwd;
    if (args[0]) {
        char abs[MAX_PATH];
        resolve_path(abs, MAX_PATH, args);
        char clean[MAX_PATH];
        strip_trailing_slash(clean, abs, MAX_PATH);
        dir = vfs_resolve(clean);
        if (!dir) {
            shell_writestring("\nls: no such directory: ");
            shell_writestring(args);
            shell_putchar('\n');
            return;
        }
    }
    if (dir->type != VFS_DIR) {
        shell_writestring("\nls: not a directory\n");
        return;
    }
    shell_putchar('\n');
    for (int i = 0; i < dir->child_count; i++) {
        inode_t *child = dir->children[i];
        if (child->type == VFS_DIR) shell_putchar('d');
        else shell_putchar('-');
        shell_writestring("  ");
        shell_writestring(child->name);
        if (child->type == VFS_DIR) shell_putchar('/');
        shell_putchar('\n');
    }
    shell_putchar('\n');
}

static void cmd_cd(char *args) {
    if (!args[0] || (args[0] == '~' && args[1] == '\0')) {
        cwd = vfs_get_root();
        return;
    }
    if (strcmp(args, "..") == 0) {
        if (cwd->parent) { cwd = cwd->parent; }
        return;
    }
    if (strcmp(args, ".") == 0) return;

    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    inode_t *d = vfs_resolve(abs);
    if (d && d->type == VFS_DIR) { cwd = d; return; }
    shell_writestring("\ncd: no such directory: ");
    shell_writestring(args);
    shell_putchar('\n');
}

static void cmd_pwd(void) {
    char path[128];
    get_cwd_path(path, sizeof(path));
    shell_writestring("\n");
    shell_writestring(path);
    shell_writestring("\n\n");
}

static void cmd_mkdir(char *args) {
    if (!args[0]) {
        shell_writestring("\nmkdir: missing operand\n");
        return;
    }
    if (ends_with_slash(args)) {
        shell_writestring("\nmkdir: invalid path\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    if (vfs_mkdir(abs) < 0) {
        shell_writestring("\nmkdir: failed to create: ");
        shell_writestring(args);
        shell_putchar('\n');
        return;
    }
}

static void cmd_touch(char *args) {
    if (!args[0]) {
        shell_writestring("\ntouch: missing operand\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    if (vfs_touch(abs) < 0) {
        shell_writestring("\ntouch: failed to create: ");
        shell_writestring(args);
        shell_putchar('\n');
    }
}

static void cmd_cat(char *args) {
    if (!args[0]) {
        shell_writestring("\ncat: missing operand\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    inode_t *file = vfs_resolve(abs);
    if (!file || file->type != VFS_FILE) {
        shell_writestring("\ncat: no such file: ");
        shell_writestring(args);
        shell_putchar('\n');
        return;
    }
    const char *content = vfs_read(file);
    shell_putchar('\n');
    if (content) {
        int i = 0;
        while (content[i] && i < file->size) {
            shell_putchar(content[i]);
            i++;
        }
        if (i > 0 && content[i - 1] != '\n') shell_putchar('\n');
    }
    shell_putchar('\n');
}

static void cmd_rm(char *args) {
    if (!args[0]) {
        shell_writestring("\nrm: missing operand\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    if (vfs_rm(abs) < 0) {
        shell_writestring("\nrm: failed to remove: ");
        shell_writestring(args);
        shell_putchar('\n');
    }
}

static void cmd_meminfo(void) {
    shell_writestring("\nmemory info: not implemented\n");
    shell_putchar('\n');
}

static void cmd_pkg(char *args) {
    if (strcmp(args, "list") == 0) {
        nx_package_t pkgs[32];
        int count = pkg_scan_repos(pkgs, 32);
        shell_writestring("\nAvailable packages:\n");
        for (int i = 0; i < count; i++) {
            shell_writestring("  ");
            shell_writestring(pkgs[i].name);
            shell_writestring(" v");
            shell_writestring(pkgs[i].version);
            shell_writestring("  ");
            shell_writestring(pkgs[i].installed ? "[INSTALLED]" : "[AVAIL]");
            shell_writestring("  ");
            shell_writestring(pkgs[i].desc);
            shell_putchar('\n');
        }
        if (count == 0) shell_writestring("  (no packages found)\n");
        shell_putchar('\n');
    } else if (strcmp(args, "installed") == 0) {
        nx_package_t pkgs[32];
        int count = pkg_scan_installed(pkgs, 32);
        shell_writestring("\nInstalled packages:\n");
        for (int i = 0; i < count; i++) {
            shell_writestring("  ");
            shell_writestring(pkgs[i].name);
            shell_writestring(" v");
            shell_writestring(pkgs[i].version);
            shell_putchar('\n');
        }
        if (count == 0) shell_writestring("  (no installed packages)\n");
        shell_putchar('\n');
    } else if (strncmp(args, "install ", 8) == 0) {
        const char *name = args + 8;
        while (*name == ' ') name++;
        if (pkg_install(name) == 0) {
            shell_writestring("\nInstalled: ");
            shell_writestring(name);
        } else {
            shell_writestring("\nInstall failed: ");
            shell_writestring(name);
        }
        shell_putchar('\n');
    } else if (strncmp(args, "remove ", 7) == 0) {
        const char *name = args + 7;
        while (*name == ' ') name++;
        if (pkg_remove(name) == 0) {
            shell_writestring("\nRemoved: ");
            shell_writestring(name);
        } else {
            shell_writestring("\nRemove failed: ");
            shell_writestring(name);
        }
        shell_putchar('\n');
    } else if (strncmp(args, "add-repo ", 9) == 0) {
        const char *repo_path = args + 9;
        while (*repo_path == ' ') repo_path++;

        char abs[MAX_PATH], full[128];
        resolve_path(abs, MAX_PATH, repo_path);
        int fi = 0;
        full[fi++] = '/'; full[fi++] = 'r'; full[fi++] = 'e'; full[fi++] = 'p';
        full[fi++] = 'o'; full[fi++] = 's'; full[fi++] = '/';
        int j = 0;
        while (abs[j] && fi < 120) { full[fi++] = abs[j]; j++; }
        full[fi] = '\0';

        if (vfs_mkdir(full) == 0) {
            shell_writestring("\nRepository added: ");
            shell_writestring(repo_path);
        } else {
            shell_writestring("\nFailed to add repo: ");
            shell_writestring(repo_path);
        }
        shell_putchar('\n');
    } else {
        shell_writestring("\npkg commands: list, installed, install <name>, remove <name>, add-repo <path>\n");
    }
}

static void cmd_net(void) {
    uint8_t mac[6];
    rtl8139_get_mac(mac);
    shell_writestring("\nRTL8139 Ethernet\n");
    shell_writestring("  MAC: ");
    for (int i = 0; i < 6; i++) {
        const char *dig = "0123456789ABCDEF";
        char hex[3] = { dig[(mac[i] >> 4) & 0xF], dig[mac[i] & 0xF], '\0' };
        shell_writestring(hex);
        if (i < 5) shell_putchar(':');
    }
    shell_putchar('\n');
    shell_writestring("  Link: ");
    shell_writestring(rtl8139_link_up() ? "UP" : "DOWN");
    shell_putchar('\n');
    shell_putchar('\n');
}

static int readchar(void);

static void cmd_cp(char *args) {
    if (!args[0]) { shell_writestring("\ncp: missing file operand\n\n"); return; }
    char src[MAX_PATH], dst[MAX_PATH];
    int i = 0;
    while (args[i] && args[i] != ' ' && i < MAX_PATH - 1) { src[i] = args[i]; i++; }
    src[i] = '\0';
    if (!args[i]) { shell_writestring("\ncp: missing destination\n\n"); return; }
    while (args[i] == ' ') i++;
    int j = 0;
    while (args[i + j] && j < MAX_PATH - 1) { dst[j] = args[i + j]; j++; }
    dst[j] = '\0';

    char abs_src[MAX_PATH], abs_dst[MAX_PATH];
    resolve_path(abs_src, MAX_PATH, src);
    resolve_path(abs_dst, MAX_PATH, dst);

    inode_t *src_node = vfs_resolve(abs_src);
    if (!src_node) { shell_writestring("\ncp: cannot stat: "); shell_writestring(src); shell_writestring("\n\n"); return; }
    if (src_node->type != VFS_FILE) { shell_writestring("\ncp: directory copy not supported\n\n"); return; }

    inode_t *dst_existing = vfs_resolve(abs_dst);
    char target[MAX_PATH];
    if (dst_existing && dst_existing->type == VFS_DIR) {
        int k = 0;
        while (abs_dst[k] && k < MAX_PATH - 1) { target[k] = abs_dst[k]; k++; }
        if (k > 0 && target[k - 1] != '/') target[k++] = '/';
        int n = 0;
        while (src_node->name[n] && k < MAX_PATH - 1) target[k++] = src_node->name[n++];
        target[k] = '\0';
    } else {
        int k = 0;
        while (abs_dst[k] && k < MAX_PATH - 1) { target[k] = abs_dst[k]; k++; }
        if (k > 1 && target[k - 1] == '/') k--;
        target[k] = '\0';
    }

    if (vfs_touch(target) < 0) {
        shell_writestring("\ncp: cannot create: "); shell_writestring(dst); shell_writestring("\n\n"); return;
    }
    inode_t *dst_node = vfs_resolve(target);
    if (dst_node && src_node->data) {
        vfs_write(dst_node, src_node->data, src_node->size);
    }
    shell_putchar('\n');
}

static void cmd_mv(char *args) {
    if (!args[0]) { shell_writestring("\nmv: missing file operand\n\n"); return; }
    char src[MAX_PATH], dst[MAX_PATH];
    int i = 0;
    while (args[i] && args[i] != ' ' && i < MAX_PATH - 1) { src[i] = args[i]; i++; }
    src[i] = '\0';
    if (!args[i]) { shell_writestring("\nmv: missing destination\n\n"); return; }
    while (args[i] == ' ') i++;
    int j = 0;
    while (args[i + j] && j < MAX_PATH - 1) { dst[j] = args[i + j]; j++; }
    dst[j] = '\0';

    char abs_src[MAX_PATH], abs_dst[MAX_PATH];
    resolve_path(abs_src, MAX_PATH, src);
    resolve_path(abs_dst, MAX_PATH, dst);

    inode_t *src_node = vfs_resolve(abs_src);
    if (!src_node) { shell_writestring("\nmv: cannot stat: "); shell_writestring(src); shell_writestring("\n\n"); return; }

    int last_slash = -1;
    for (int k = 0; abs_src[k]; k++) if (abs_src[k] == '/') last_slash = k;

    char parent_path[MAX_PATH];
    if (last_slash <= 0) parent_path[0] = '\0';
    else { for (int k = 0; k < last_slash; k++) parent_path[k] = abs_src[k]; parent_path[last_slash] = '\0'; }
    inode_t *src_parent = vfs_resolve(parent_path);
    if (!src_parent) { shell_writestring("\nmv: internal error\n\n"); return; }

    int found = 0;
    for (int k = 0; k < src_parent->child_count; k++) {
        if (src_parent->children[k] == src_node) {
            for (int m = k; m < src_parent->child_count - 1; m++)
                src_parent->children[m] = src_parent->children[m + 1];
            src_parent->child_count--;
            src_parent->children[src_parent->child_count] = 0;
            found = 1;
            break;
        }
    }
    if (!found) { shell_writestring("\nmv: internal error\n\n"); return; }

    inode_t *dst_existing = vfs_resolve(abs_dst);
    if (dst_existing && dst_existing->type == VFS_DIR) {
        src_node->parent = dst_existing;
        dst_existing->children[dst_existing->child_count++] = src_node;
    } else {
        int ls2 = -1;
        for (int k = 0; abs_dst[k]; k++) if (abs_dst[k] == '/') ls2 = k;
        char dst_parent_path[MAX_PATH];
        if (ls2 <= 0) dst_parent_path[0] = '\0';
        else { for (int k = 0; k < ls2; k++) dst_parent_path[k] = abs_dst[k]; dst_parent_path[ls2] = '\0'; }
        inode_t *dst_parent = vfs_resolve(dst_parent_path);
        if (!dst_parent || dst_parent->type != VFS_DIR) {
            src_parent->children[src_parent->child_count++] = src_node;
            src_node->parent = src_parent;
            shell_writestring("\nmv: cannot move to destination\n\n"); return;
        }
        const char *new_name = (ls2 >= 0) ? abs_dst + ls2 + 1 : abs_dst;
        int n = 0;
        while (new_name[n] && n < MAX_NAME - 1) { src_node->name[n] = new_name[n]; n++; }
        src_node->name[n] = '\0';
        src_node->parent = dst_parent;
        dst_parent->children[dst_parent->child_count++] = src_node;
    }
    shell_putchar('\n');
}

static void cmd_whoami(void) {
    shell_writestring("\nroot\n\n");
}

static void cmd_hostname(void) {
    shell_writestring("\nnexos\n\n");
}

static void cmd_uname(char *args) {
    (void)args;
    shell_writestring("\nNexOS v0.6\n\n");
}

static void cmd_id(void) {
    shell_writestring("\nuid=0(root) gid=0(root)\n\n");
}

static void cmd_true(void) {
    shell_putchar('\n');
}

static void cmd_false(void) {
    shell_putchar('\n');
}

static void cmd_yes(void) {
    shell_putchar('\n');
    while (1) {
        shell_writestring("y\n");
        int c = readchar();
        if (c == 17 || c == 3) break;
    }
    shell_putchar('\n');
}

static void cmd_wc(char *args) {
    if (!args[0]) {
        shell_writestring("\nwc: missing operand\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    inode_t *file = vfs_resolve(abs);
    if (!file || file->type != VFS_FILE) {
        shell_writestring("\nwc: no such file: ");
        shell_writestring(args);
        shell_putchar('\n');
        return;
    }
    const char *content = vfs_read(file);
    if (!content) { shell_writestring("\n0 0 0\n\n"); return; }

    int lines = 0, words = 0, chars = file->size;
    int in_word = 0;
    for (int i = 0; i < chars; i++) {
        char c = content[i];
        if (c == '\n') lines++;
        if (c == ' ' || c == '\n' || c == '\t') in_word = 0;
        else if (!in_word) { words++; in_word = 1; }
    }
    char buf[12];
    shell_putchar('\n');
    int_to_str(lines, buf); shell_writestring(buf); shell_putchar(' ');
    int_to_str(words, buf); shell_writestring(buf); shell_putchar(' ');
    int_to_str(chars, buf); shell_writestring(buf);
    shell_writestring("  ");
    shell_writestring(args);
    shell_writestring("\n\n");
}

static void cmd_head(char *args) {
    if (!args[0]) {
        shell_writestring("\nhead: missing operand\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    inode_t *file = vfs_resolve(abs);
    if (!file || file->type != VFS_FILE) {
        shell_writestring("\nhead: no such file: ");
        shell_writestring(args);
        shell_putchar('\n');
        return;
    }
    const char *content = vfs_read(file);
    shell_putchar('\n');
    if (content) {
        int lines = 0;
        for (int i = 0; i < file->size && lines < 10; i++) {
            shell_putchar(content[i]);
            if (content[i] == '\n') lines++;
        }
    }
    shell_putchar('\n');
}

static void cmd_cal(void) {
    rtc_time_t t;
    rtc_read(&t);
    int year = t.year, month = t.month;

    int y = year, m = month;
    if (m < 3) { m += 12; y--; }
    int k = y % 100, j = y / 100;
    int dow = (1 + 13*(m+1)/5 + k + k/4 + j/4 + 5*j) % 7;
    dow = (dow + 6) % 7;

    int days_in_month[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)
        days_in_month[1] = 29;
    int days = days_in_month[month - 1];

    const char *months[] = {"January","February","March","April","May","June",
                           "July","August","September","October","November","December"};

    shell_putchar('\n');
    shell_writestring("     ");
    shell_writestring(months[month-1]);
    shell_writestring(" ");
    char buf[8];
    int_to_str(year, buf);
    shell_writestring(buf);
    shell_writestring("\n  Mo Tu We Th Fr Sa Su\n");

    for (int i = 0; i < dow; i++)
        shell_writestring("   ");

    for (int d = 1; d <= days; d++) {
        if (d < 10) shell_putchar(' ');
        int_to_str(d, buf);
        shell_writestring(buf);
        shell_putchar(' ');
        if ((dow + d) % 7 == 0) shell_putchar('\n');
    }
    shell_putchar('\n');
    shell_putchar('\n');
}

static void cmd_hexdump(char *args) {
    if (!args[0]) {
        shell_writestring("\nhexdump: missing operand\n");
        return;
    }
    char abs[MAX_PATH];
    resolve_path(abs, MAX_PATH, args);
    inode_t *file = vfs_resolve(abs);
    if (!file || file->type != VFS_FILE) {
        shell_writestring("\nhexdump: no such file: ");
        shell_writestring(args);
        shell_putchar('\n');
        return;
    }
    const char *content = vfs_read(file);
    shell_putchar('\n');
    if (content) {
        const char *hex = "0123456789ABCDEF";
        for (int i = 0; i < (int)file->size; i += 16) {
            char buf[12];
            int_to_str(i, buf);
            int pad = 5;
            for (int p = 0; buf[p]; p++) pad--;
            while (pad-- > 0) shell_putchar('0');
            shell_writestring(buf);
            shell_writestring("  ");
            for (int j = 0; j < 16; j++) {
                if (i + j < (int)file->size) {
                    unsigned char c = content[i + j];
                    shell_putchar(hex[c >> 4]);
                    shell_putchar(hex[c & 0xF]);
                } else {
                    shell_writestring("  ");
                }
                if (j == 7) shell_putchar(' ');
                shell_putchar(' ');
            }
            shell_writestring(" |");
            for (int j = 0; j < 16 && i + j < (int)file->size; j++) {
                unsigned char c = content[i + j];
                shell_putchar(c >= 32 && c < 127 ? c : '.');
            }
            for (int j = 0; j < 16 && i + j >= (int)file->size; j++)
                shell_putchar(' ');
            shell_writestring("|\n");
        }
    }
    shell_putchar('\n');
}

static int strncmp(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (a[i] == '\0') return 0;
    }
    return 0;
}

static int parse_and_execute(char *cmd) {
    while (*cmd == ' ') cmd++;

    if (cmd[0] == '\0') return 0;

    char *args = cmd;
    while (*args && *args != ' ') args++;
    if (*args) {
        *args = '\0';
        args++;
        while (*args == ' ') args++;
    }

    if (strcmp(cmd, "help") == 0) {
        cmd_help();
    } else if (strcmp(cmd, "clear") == 0) {
        cmd_clear();
    } else if (strcmp(cmd, "echo") == 0) {
        cmd_echo(args);
    } else if (strcmp(cmd, "whoami") == 0) {
        cmd_whoami();
    } else if (strcmp(cmd, "hostname") == 0) {
        cmd_hostname();
    } else if (strcmp(cmd, "uname") == 0) {
        cmd_uname(args);
    } else if (strcmp(cmd, "id") == 0) {
        cmd_id();
    } else if (strcmp(cmd, "true") == 0) {
        cmd_true();
    } else if (strcmp(cmd, "false") == 0) {
        cmd_false();
    } else if (strcmp(cmd, "yes") == 0) {
        cmd_yes();
    } else if (strcmp(cmd, "wc") == 0) {
        cmd_wc(args);
    } else if (strcmp(cmd, "head") == 0) {
        cmd_head(args);
    } else if (strcmp(cmd, "cal") == 0) {
        cmd_cal();
    } else if (strcmp(cmd, "hexdump") == 0) {
        cmd_hexdump(args);
    } else if (strcmp(cmd, "uptime") == 0) {
        cmd_uptime();
    } else if (strcmp(cmd, "version") == 0) {
        cmd_version();
    } else if (strcmp(cmd, "reboot") == 0) {
        cmd_reboot();
    } else if (strcmp(cmd, "shutdown") == 0) {
        cmd_shutdown();
    } else if (strcmp(cmd, "meminfo") == 0) {
        cmd_meminfo();
    } else if (strcmp(cmd, "cpuinfo") == 0) {
        cmd_cpuinfo();
    } else if (strcmp(cmd, "pci") == 0) {
        cmd_pci();
    } else if (strcmp(cmd, "wifi") == 0) {
        cmd_wifi(args);
    } else if (strcmp(cmd, "date") == 0) {
        cmd_date();
    } else if (strcmp(cmd, "ls") == 0) {
        cmd_ls(args);
    } else if (strcmp(cmd, "cd") == 0) {
        cmd_cd(args);
    } else if (strcmp(cmd, "pwd") == 0) {
        cmd_pwd();
    } else if (strcmp(cmd, "mkdir") == 0) {
        cmd_mkdir(args);
    } else if (strcmp(cmd, "touch") == 0) {
        cmd_touch(args);
    } else if (strcmp(cmd, "cat") == 0) {
        cmd_cat(args);
    } else if (strcmp(cmd, "cp") == 0) {
        cmd_cp(args);
    } else if (strcmp(cmd, "mv") == 0) {
        cmd_mv(args);
    } else if (strcmp(cmd, "edit") == 0) {
        shell_writestring("\nuse echo > <file>\n");
    } else if (strcmp(cmd, "desktop") == 0) {
        desktop_run();
        print_prompt();
    } else if (strcmp(cmd, "pkg") == 0) {
        cmd_pkg(args);
    } else if (strcmp(cmd, "net") == 0) {
        shell_putchar('\n');
        if (rtl8139_present()) cmd_net();
        else shell_writestring("No network adapter found\n\n");
    } else if (strcmp(cmd, "disk") == 0) {
        if (strcmp(args, "mount") == 0) {
            shell_putchar('\n');
            if (disk_mount() == 0) shell_writestring("disk mounted\n\n");
            else shell_writestring("disk mount failed\n\n");
        } else if (strcmp(args, "ls") == 0) {
            shell_putchar('\n');
            if (!disk_is_mounted()) shell_writestring("disk not mounted (try 'disk mount')\n\n");
            else disk_ls();
            shell_putchar('\n');
        } else if (strncmp(args, "cat ", 4) == 0) {
            shell_putchar('\n');
            if (!disk_is_mounted()) shell_writestring("disk not mounted (try 'disk mount')\n\n");
            else disk_cat(args + 4);
            shell_putchar('\n');
        } else if (strcmp(args, "info") == 0) {
            shell_putchar('\n');
            if (!disk_is_mounted()) shell_writestring("disk not mounted (try 'disk mount')\n\n");
            else disk_info();
            shell_putchar('\n');
        } else {
            shell_writestring("\ndisk commands: mount, ls, cat <file>, info\n");
        }
    } else if (strcmp(cmd, "rm") == 0) {
        cmd_rm(args);
    } else {
        shell_writestring("\nunknown command: ");
        shell_writestring(cmd);
        shell_writestring(" (try 'help')\n");
    }

    return 1;
}

static int strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int readchar(void) {
    return keyboard_readkey();
}

void shell_init(void) {
    cmd_pos = 0;
    vfs_init();
    cwd = vfs_get_root();
}

void shell_run(void) {
    keyboard_reset_modifiers();
    keyboard_flush_buffer();
    serial_flush_buffers();
    shell_writestring("\nNexOS v0.6 - Interactive Shell\n");
    shell_writestring("Type 'help' for available commands.\n\n");
    print_prompt();

    while (1) {
        char c = (char)readchar();

        if (c == '\n' || c == '\r') {
            shell_putchar('\n');
            cmd_buf[cmd_pos] = '\0';
            if (cmd_pos > 0) {
                parse_and_execute(cmd_buf);
            }
            cmd_pos = 0;
            print_prompt();
        } else if (c == '\b' || c == 127) {
            if (cmd_pos > 0) {
                cmd_pos--;
                vga_putchar('\b');
                serial_writestring("\b \b");
            }
        } else if (c >= ' ' && c <= '~') {
            if (cmd_pos < MAX_CMD_LEN - 1) {
                cmd_buf[cmd_pos++] = c;
                shell_putchar(c);
            }
        }
    }
}
