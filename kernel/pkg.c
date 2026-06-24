#include "include/pkg.h"
#include "include/vfs.h"
#include "include/vga.h"
#include "include/serial.h"

static int strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void strcpy(char *dst, const char *src) {
    int i = 0;
    while (src[i]) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static char *strchr(char *s, char c) {
    while (*s) { if (*s == c) return s; s++; }
    return 0;
}

static int mkdir_p(const char *path) {
    char p[128];
    int i = 0;
    while (path[i]) {
        if (path[i] == '/') {
            char c = p[i];
            p[i] = '\0';
            inode_t *n = vfs_resolve(p);
            if (!n) vfs_mkdir(p);
            p[i] = c;
        }
        p[i] = path[i];
        i++;
    }
    p[i] = '\0';
    if (!vfs_resolve(p)) return vfs_mkdir(p);
    return 0;
}

int parse_nx(inode_t *file, nx_package_t *pkg) {
    const char *data = vfs_read(file);
    if (!data) return -1;

    pkg->name[0] = '\0';
    pkg->version[0] = '\0';
    pkg->desc[0] = '\0';
    pkg->icon[0] = '\0';
    pkg->entry[0] = '\0';

    char line[256];
    int li = 0;
    for (int i = 0; data[i]; i++) {
        if (data[i] == '\n' || data[i] == '\r') {
            if (li == 0) continue;
            line[li] = '\0';

            if (line[0] == '-' && line[1] == '-' && line[2] == '-') break;

            char *eq = strchr(line, '=');
            if (eq) {
                *eq = '\0';
                char *val = eq + 1;
                if (strcmp(line, "name") == 0)    strcpy(pkg->name, val);
                if (strcmp(line, "version") == 0) strcpy(pkg->version, val);
                if (strcmp(line, "desc") == 0)    strcpy(pkg->desc, val);
                if (strcmp(line, "icon") == 0)    strcpy(pkg->icon, val);
                if (strcmp(line, "entry") == 0)   strcpy(pkg->entry, val);
            }
            li = 0;
        } else {
            if (li < 255) line[li++] = data[i];
        }
    }

    return (pkg->name[0] != '\0') ? 0 : -1;
}

void pkg_init(void) {
    mkdir_p("/apps");
    mkdir_p("/repos/default");
}

int pkg_scan_repos(nx_package_t *pkgs, int max) {
    int count = 0;
    inode_t *repos = vfs_resolve("/repos");
    if (!repos || repos->type != VFS_DIR) return 0;

    for (int r = 0; r < repos->child_count && count < max; r++) {
        inode_t *repo = repos->children[r];
        if (repo->type != VFS_DIR) continue;

        for (int i = 0; i < repo->child_count && count < max; i++) {
            inode_t *child = repo->children[i];
            if (child->type == VFS_FILE) {
                const char *name = child->name;
                int len = strlen(name);
                if (len > 3 && strcmp(name + len - 3, ".nx") == 0) {
                    if (parse_nx(child, &pkgs[count]) == 0) {
                        pkgs[count].installed = pkg_is_installed(pkgs[count].name);
                        count++;
                    }
                }
            }
        }
    }
    return count;
}

int pkg_scan_installed(nx_package_t *pkgs, int max) {
    int count = 0;
    inode_t *apps = vfs_resolve("/apps");
    if (!apps || apps->type != VFS_DIR) return 0;

    for (int i = 0; i < apps->child_count && count < max; i++) {
        inode_t *dir = apps->children[i];
        if (dir->type != VFS_DIR) continue;

        char path[128];
        int pi = 0;
        path[pi++] = '/'; path[pi++] = 'a'; path[pi++] = 'p'; path[pi++] = 'p';
        path[pi++] = 's'; path[pi++] = '/';
        int j = 0;
        while (dir->name[j] && pi < 120) path[pi++] = dir->name[j++];
        path[pi++] = '/'; path[pi++] = 'p'; path[pi++] = 'a'; path[pi++] = 'c';
        path[pi++] = 'k'; path[pi++] = 'a'; path[pi++] = 'g'; path[pi++] = 'e';
        path[pi++] = '.'; path[pi++] = 'n'; path[pi++] = 'x';
        path[pi] = '\0';

        inode_t *file = vfs_resolve(path);
        if (file && file->type == VFS_FILE) {
            if (parse_nx(file, &pkgs[count]) == 0) {
                pkgs[count].installed = 1;
                count++;
            }
        }
    }
    return count;
}

static inode_t *find_repo_pkg(const char *name) {
    inode_t *repos = vfs_resolve("/repos");
    if (!repos || repos->type != VFS_DIR) return 0;

    for (int r = 0; r < repos->child_count; r++) {
        inode_t *repo = repos->children[r];
        if (repo->type != VFS_DIR) continue;

        for (int i = 0; i < repo->child_count; i++) {
            inode_t *child = repo->children[i];
            if (child->type != VFS_FILE) continue;
            int l = strlen(child->name);
            if (l <= 3 || strcmp(child->name + l - 3, ".nx") != 0) continue;

            nx_package_t p;
            if (parse_nx(child, &p) == 0 && strcmp(p.name, name) == 0)
                return child;
        }
    }
    return 0;
}

int pkg_install(const char *name) {
    if (pkg_is_installed(name)) return -1;

    inode_t *src = find_repo_pkg(name);
    if (!src) return -1;

    const char *data = vfs_read(src);
    if (!data) return -1;

    int slen = 0;
    while (data[slen]) slen++;

    char dirpath[128];
    int pi = 0;
    char *p = dirpath;
    p[pi++] = '/'; p[pi++] = 'a'; p[pi++] = 'p'; p[pi++] = 'p'; p[pi++] = 's'; p[pi++] = '/';
    int j = 0;
    while (name[j] && pi < 120) p[pi++] = name[j++];
    p[pi] = '\0';

    if (vfs_mkdir(dirpath) < 0) return -1;

    p[pi++] = '/'; p[pi++] = 'p'; p[pi++] = 'a'; p[pi++] = 'c'; p[pi++] = 'k';
    p[pi++] = 'a'; p[pi++] = 'g'; p[pi++] = 'e'; p[pi++] = '.'; p[pi++] = 'n'; p[pi++] = 'x';
    p[pi] = '\0';

    if (vfs_touch(dirpath) < 0) return -1;
    inode_t *dst = vfs_resolve(dirpath);
    if (!dst) return -1;

    vfs_write(dst, data, slen);
    return 0;
}

int pkg_remove(const char *name) {
    char dirpath[128];
    int pi = 0;
    char *p = dirpath;
    p[pi++] = '/'; p[pi++] = 'a'; p[pi++] = 'p'; p[pi++] = 'p'; p[pi++] = 's'; p[pi++] = '/';
    int j = 0;
    while (name[j] && pi < 120) p[pi++] = name[j++];
    p[pi] = '\0';

    p[pi++] = '/'; p[pi++] = 'p'; p[pi++] = 'a'; p[pi++] = 'c'; p[pi++] = 'k';
    p[pi++] = 'a'; p[pi++] = 'g'; p[pi++] = 'e'; p[pi++] = '.'; p[pi++] = 'n'; p[pi++] = 'x';
    p[pi] = '\0';

    inode_t *file = vfs_resolve(dirpath);
    if (!file) return -1;

    int i = 0;
    while (dirpath[i]) i++;
    while (i > 0 && dirpath[i] != '/') i--;
    dirpath[i] = '\0';

    return vfs_rm(dirpath);
}

int pkg_is_installed(const char *name) {
    char path[128];
    int pi = 0;
    path[pi++] = '/'; path[pi++] = 'a'; path[pi++] = 'p'; path[pi++] = 'p'; path[pi++] = 's'; path[pi++] = '/';
    int j = 0;
    while (name[j] && pi < 120) path[pi++] = name[j++];
    path[pi++] = '/'; path[pi++] = 'p'; path[pi++] = 'a'; path[pi++] = 'c'; path[pi++] = 'k';
    path[pi++] = 'a'; path[pi++] = 'g'; path[pi++] = 'e'; path[pi++] = '.'; path[pi++] = 'n'; path[pi++] = 'x';
    path[pi] = '\0';

    inode_t *file = vfs_resolve(path);
    return (file && file->type == VFS_FILE) ? 1 : 0;
}

int pkg_write(const char *name, const char *version, const char *desc,
              const char *icon, const char *entry, const char *content) {
    char path[128];
    int pi = 0;
    path[pi++] = '/'; path[pi++] = 'r'; path[pi++] = 'e'; path[pi++] = 'p'; path[pi++] = 'o';
    path[pi++] = 's'; path[pi++] = '/'; path[pi++] = 'd'; path[pi++] = 'e'; path[pi++] = 'f';
    path[pi++] = 'a'; path[pi++] = 'u'; path[pi++] = 'l'; path[pi++] = 't'; path[pi++] = '/';
    int j = 0;
    while (name[j] && pi < 110) path[pi++] = name[j++];
    path[pi++] = '.'; path[pi++] = 'n'; path[pi++] = 'x';
    path[pi] = '\0';

    if (vfs_touch(path) < 0) return -1;
    inode_t *file = vfs_resolve(path);
    if (!file) return -1;

    char buf[512];
    int bl = 0;

    struct kv { const char *k; const char *v; } pairs[5];
    pairs[0].k = "name=";    pairs[0].v = name;
    pairs[1].k = "version="; pairs[1].v = version;
    pairs[2].k = "desc=";    pairs[2].v = desc;
    pairs[3].k = "icon=";    pairs[3].v = icon;
    pairs[4].k = "entry=";   pairs[4].v = entry;

    for (int pi = 0; pi < 5; pi++) {
        if (!pairs[pi].v) continue;
        int ki = 0;
        while (pairs[pi].k[ki] && bl < 500) buf[bl++] = pairs[pi].k[ki++];
        int vi = 0;
        while (pairs[pi].v[vi] && bl < 500) buf[bl++] = pairs[pi].v[vi++];
        if (bl < 500) buf[bl++] = '\n';
    }
    if (bl < 500) { buf[bl++] = '-'; buf[bl++] = '-'; buf[bl++] = '-'; buf[bl++] = '\n'; }
    if (content) {
        int ci = 0;
        while (content[ci] && bl < 500) buf[bl++] = content[ci++];
    }
    buf[bl] = '\0';

    return vfs_write(file, buf, bl);
}

int pkg_run(const char *name) {
    (void)name;
    return -1;
}
