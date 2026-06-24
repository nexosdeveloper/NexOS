#ifndef NEXOS_PKG_H
#define NEXOS_PKG_H

#include <stdint.h>
#include "vfs.h"

#define PKG_NAME_MAX  32
#define PKG_VER_MAX   16
#define PKG_DESC_MAX  128
#define PKG_ICON_MAX  4
#define PKG_ENTRY_MAX 32

typedef struct {
    char name[PKG_NAME_MAX];
    char version[PKG_VER_MAX];
    char desc[PKG_DESC_MAX];
    char icon[PKG_ICON_MAX];
    char entry[PKG_ENTRY_MAX];
    int  installed;
} nx_package_t;

void pkg_init(void);
int  pkg_scan_repos(nx_package_t *pkgs, int max);
int  pkg_scan_installed(nx_package_t *pkgs, int max);
int  pkg_install(const char *name);
int  pkg_remove(const char *name);
int  pkg_is_installed(const char *name);
int  pkg_write(const char *name, const char *version, const char *desc,
               const char *icon, const char *entry, const char *content);
int  pkg_run(const char *name);
int  parse_nx(inode_t *file, nx_package_t *pkg);

#endif
