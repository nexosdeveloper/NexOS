#ifndef NEXOS_DISK_H
#define NEXOS_DISK_H

int disk_mount(void);
int disk_is_mounted(void);
int disk_ls(void);
int disk_cat(const char *name);
int disk_info(void);

#endif
