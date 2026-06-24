#include "include/vfs.h"

#define MAX_NODES 64
#define DATA_POOL_SIZE 4096

static inode_t node_pool[MAX_NODES];
static int node_count;
static char data_pool[DATA_POOL_SIZE];
static int data_used;

int vfs_get_node_count(void) { return node_count; }
int vfs_get_max_nodes(void) { return MAX_NODES; }
int vfs_get_data_used(void) { return data_used; }
int vfs_get_data_pool_size(void) { return DATA_POOL_SIZE; }

static void *alloc_inode(void) {
    if (node_count >= MAX_NODES) return 0;
    node_pool[node_count].name[0] = '\0';
    node_pool[node_count].type = 0;
    node_pool[node_count].size = 0;
    node_pool[node_count].data = 0;
    node_pool[node_count].parent = 0;
    node_pool[node_count].child_count = 0;
    for (int i = 0; i < MAX_CHILDREN; i++) {
        node_pool[node_count].children[i] = 0;
    }
    return &node_pool[node_count++];
}

static void *alloc_data(int size) {
    if (data_used + size > DATA_POOL_SIZE) return 0;
    void *ptr = &data_pool[data_used];
    data_used += size;
    return ptr;
}

static inode_t *create_inode(const char *name, int type, inode_t *parent) {
    inode_t *node = (inode_t *)alloc_inode();
    if (!node) return 0;

    int i = 0;
    while (name[i] && i < MAX_NAME - 1) {
        node->name[i] = name[i];
        i++;
    }
    node->name[i] = '\0';
    node->type = type;
    node->size = 0;
    node->data = 0;
    node->parent = parent;
    node->child_count = 0;
    return node;
}

void vfs_init(void) {
    node_count = 0;
    data_used = 0;
    inode_t *root = (inode_t *)alloc_inode();
    root->name[0] = '/';
    root->name[1] = '\0';
    root->type = VFS_DIR;
    root->parent = 0;
}

inode_t *vfs_get_root(void) {
    return &node_pool[0];
}

static inode_t *find_child(inode_t *dir, const char *name) {
    for (int i = 0; i < dir->child_count; i++) {
        inode_t *child = dir->children[i];
        int match = 1;
        for (int j = 0; j < MAX_NAME; j++) {
            if (child->name[j] != name[j]) { match = 0; break; }
            if (name[j] == '\0') break;
        }
        if (match) return child;
    }
    return 0;
}

static int add_child(inode_t *dir, inode_t *child) {
    if (dir->child_count >= MAX_CHILDREN) return -1;
    dir->children[dir->child_count++] = child;
    child->parent = dir;
    return 0;
}

static int strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static void strcpy(char *dst, const char *src) {
    int i = 0;
    while (src[i] && i < MAX_NAME - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

inode_t *vfs_resolve(const char *path) {
    if (!path || path[0] == '\0') return vfs_get_root();

    inode_t *current;
    if (path[0] == '/') {
        current = vfs_get_root();
        path++;
    } else {
        return 0;
    }

    if (path[0] == '\0') return current;

    char component[MAX_NAME];
    int comp_idx = 0;

    while (1) {
        comp_idx = 0;
        while (*path && *path != '/' && comp_idx < MAX_NAME - 1) {
            component[comp_idx++] = *path;
            path++;
        }
        component[comp_idx] = '\0';

        if (component[0] == '\0') break;

        if (strcmp(component, "..") == 0) {
            if (current->parent) current = current->parent;
            if (*path == '\0') return current;
            if (*path == '/') path++;
            continue;
        }
        if (strcmp(component, ".") == 0) {
            if (*path == '\0') return current;
            if (*path == '/') path++;
            continue;
        }

        inode_t *child = find_child(current, component);
        if (!child) return 0;
        current = child;

        if (*path == '\0') return current;
        if (*path == '/') path++;
    }

    return current;
}

int vfs_mkdir(const char *path) {
    char dirpath[MAX_PATH];
    char name[MAX_NAME];
    int i;

    for (i = 0; path[i] && i < MAX_PATH - 1; i++) dirpath[i] = path[i];
    dirpath[i] = '\0';

    int last_slash = -1;
    for (int j = 0; dirpath[j]; j++) {
        if (dirpath[j] == '/') last_slash = j;
    }

    if (last_slash < 0) {
        inode_t *parent = vfs_get_root();
        strcpy(name, dirpath);
        inode_t *node = create_inode(name, VFS_DIR, parent);
        if (!node) return -1;
        return add_child(parent, node);
    }

    if (last_slash == 0) {
        strcpy(name, dirpath + 1);
        inode_t *parent = vfs_get_root();
        inode_t *node = create_inode(name, VFS_DIR, parent);
        if (!node) return -1;
        return add_child(parent, node);
    }

    dirpath[last_slash] = '\0';
    strcpy(name, dirpath + last_slash + 1);

    inode_t *parent = vfs_resolve(dirpath);
    if (!parent || parent->type != VFS_DIR) return -1;

    inode_t *node = create_inode(name, VFS_DIR, parent);
    if (!node) return -1;
    return add_child(parent, node);
}

int vfs_touch(const char *path) {
    char dirpath[MAX_PATH];
    char name[MAX_NAME];
    int i;

    for (i = 0; path[i] && i < MAX_PATH - 1; i++) dirpath[i] = path[i];
    dirpath[i] = '\0';

    int last_slash = -1;
    for (int j = 0; dirpath[j]; j++) {
        if (dirpath[j] == '/') last_slash = j;
    }

    inode_t *parent;
    if (last_slash < 0) {
        parent = vfs_get_root();
        strcpy(name, dirpath);
    } else if (last_slash == 0) {
        parent = vfs_get_root();
        strcpy(name, dirpath + 1);
    } else {
        dirpath[last_slash] = '\0';
        strcpy(name, dirpath + last_slash + 1);
        parent = vfs_resolve(dirpath);
        if (!parent || parent->type != VFS_DIR) return -1;
    }

    if (find_child(parent, name)) return -1;

    inode_t *node = create_inode(name, VFS_FILE, parent);
    if (!node) return -1;
    return add_child(parent, node);
}

int vfs_rm(const char *path) {
    char name[MAX_NAME];
    int i;

    int last_slash = -1;
    for (int j = 0; path[j]; j++) {
        if (path[j] == '/') last_slash = j;
    }

    inode_t *parent;
    if (last_slash < 0) {
        parent = vfs_get_root();
        strcpy(name, path);
    } else if (last_slash == 0) {
        parent = vfs_get_root();
        for (i = 0; path[i + 1] && i < MAX_NAME - 1; i++) name[i] = path[i + 1];
        name[i] = '\0';
    } else {
        for (i = 0; i < last_slash && i < MAX_PATH - 1; i++);
        char dirpath[MAX_PATH];
        for (i = 0; i < last_slash; i++) dirpath[i] = path[i];
        dirpath[i] = '\0';
        for (i = 0; path[last_slash + 1 + i] && i < MAX_NAME - 1; i++) name[i] = path[last_slash + 1 + i];
        name[i] = '\0';
        parent = vfs_resolve(dirpath);
        if (!parent || parent->type != VFS_DIR) return -1;
    }

    for (i = 0; i < parent->child_count; i++) {
        int match = 1;
        for (int j = 0; j < MAX_NAME; j++) {
            if (parent->children[i]->name[j] != name[j]) { match = 0; break; }
            if (name[j] == '\0') break;
        }
        if (match) {
            if (parent->children[i]->data) {
                /* free would go here */
            }
            for (int k = i; k < parent->child_count - 1; k++) {
                parent->children[k] = parent->children[k + 1];
            }
            parent->child_count--;
            parent->children[parent->child_count] = 0;
            return 0;
        }
    }
    return -1;
}

int vfs_write(inode_t *file, const char *data, int size) {
    if (!file || file->type != VFS_FILE) return -1;
    if (size < 0) return -1;

    if (file->data && file->size >= size) {
        for (int i = 0; i < size; i++) file->data[i] = data[i];
        file->size = size;
        return size;
    }

    char *buf = (char *)alloc_data(size + 1);
    if (!buf) return -1;

    for (int i = 0; i < size; i++) buf[i] = data[i];
    buf[size] = '\0';

    file->data = buf;
    file->size = size;
    return size;
}

const char *vfs_read(inode_t *file) {
    if (!file || file->type != VFS_FILE) return 0;
    return file->data;
}
