#ifndef NEXOS_VFS_H
#define NEXOS_VFS_H

#define VFS_FILE 0
#define VFS_DIR 1
#define MAX_NAME 64
#define MAX_CHILDREN 32
#define MAX_PATH 256

typedef struct inode {
    char name[MAX_NAME];
    int type;
    int size;
    char *data;
    struct inode *parent;
    struct inode *children[MAX_CHILDREN];
    int child_count;
} inode_t;

void vfs_init(void);
inode_t *vfs_get_root(void);
inode_t *vfs_resolve(const char *path);
inode_t *vfs_resolve_relative(const char *path, inode_t *cwd);
int vfs_mkdir(const char *path);
int vfs_touch(const char *path);
int vfs_rm(const char *path);
int vfs_write(inode_t *file, const char *data, int size);
const char *vfs_read(inode_t *file);
int vfs_get_node_count(void);
int vfs_get_max_nodes(void);
int vfs_get_data_used(void);
int vfs_get_data_pool_size(void);

#endif
