#include "dir_manager.h"

#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct listing {
    char *name;
    char suffix;
};

struct inode {
    dev_t dev;
    ino_t ino;
};

struct inode_set {
    struct inode *items;
    size_t count;
    size_t capacity;
};

struct path_stack {
    char **items;
    size_t count;
    size_t capacity;
};

static int skip_name(const char *name)
{
    return strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

static void *grow_array(void *items, size_t *capacity, size_t item_size)
{
    size_t next = *capacity == 0 ? 16 : *capacity * 2;
    void *p;

    if (next < *capacity || next > SIZE_MAX / item_size) {
        errno = ENOMEM;
        return NULL;
    }
    p = realloc(items, next * item_size);
    if (p != NULL)
        *capacity = next;
    return p;
}

static char *join_path(const char *dir, const char *name)
{
    size_t d = strlen(dir), n = strlen(name);
    char *path;

    if (d > SIZE_MAX - n - 2) {
        errno = ENOMEM;
        return NULL;
    }
    path = malloc(d + n + 2);
    if (path != NULL)
        snprintf(path, d + n + 2, "%s%s%s", dir,
                 d > 0 && dir[d - 1] == '/' ? "" : "/", name);
    return path;
}

static char suffix_for(mode_t mode)
{
    if (S_ISDIR(mode))
        return '/';
    if (S_ISLNK(mode))
        return '@';
    if (S_ISREG(mode) && (mode & (S_IXUSR | S_IXGRP | S_IXOTH)))
        return '*';
    return '\0';
}

static int compare_names(const void *a, const void *b)
{
    const struct listing *left = a, *right = b;
    return strcmp(left->name, right->name);
}

int cmd_myls(int argc, char **argv)
{
    const char *path;
    DIR *dir;
    struct listing *items = NULL;
    size_t count = 0, capacity = 0;
    int status = 0;

    if (argc < 2 || argc > 3 || strcmp(argv[1], "-F") != 0) {
        fprintf(stderr, "Usage: myls -F [directory]\n");
        return 1;
    }
    path = argc == 3 ? argv[2] : ".";
    dir = opendir(path);
    if (dir == NULL) {
        perror(path);
        return 1;
    }

    for (;;) {
        struct dirent *entry;
        struct stat st;
        char *full, *name;

        errno = 0;
        entry = readdir(dir);
        if (entry == NULL) {
            if (errno != 0) {
                perror(path);
                status = 1;
            }
            break;
        }
        if (skip_name(entry->d_name))
            continue;
        full = join_path(path, entry->d_name);
        if (full == NULL) {
            perror(path);
            status = 1;
            break;
        }
        if (lstat(full, &st) < 0) {
            perror(full);
            free(full);
            status = 1;
            continue;
        }
        free(full);

        if (count == capacity) {
            void *p = grow_array(items, &capacity, sizeof(*items));
            if (p == NULL) {
                perror(path);
                status = 1;
                break;
            }
            items = p;
        }
        name = strdup(entry->d_name);
        if (name == NULL) {
            perror(path);
            status = 1;
            break;
        }
        items[count++] = (struct listing){name, suffix_for(st.st_mode)};
    }
    if (closedir(dir) < 0) {
        perror(path);
        status = 1;
    }

    if (count > 1)
        qsort(items, count, sizeof(*items), compare_names);
    for (size_t i = 0; i < count; i++) {
        int result = items[i].suffix == '\0'
            ? printf("%s\n", items[i].name)
            : printf("%s%c\n", items[i].name, items[i].suffix);
        if (result < 0 && status == 0) {
            perror("myls: stdout");
            status = 1;
        }
        free(items[i].name);
    }
    free(items);
    return status;
}

/* Returns 1 for a new inode, 0 for an existing one, -1 on allocation failure. */
static int remember_inode(struct inode_set *set, const struct stat *st)
{
    for (size_t i = 0; i < set->count; i++)
        if (set->items[i].dev == st->st_dev && set->items[i].ino == st->st_ino)
            return 0;

    if (set->count == set->capacity) {
        void *p = grow_array(set->items, &set->capacity, sizeof(*set->items));
        if (p == NULL)
            return -1;
        set->items = p;
    }
    set->items[set->count++] = (struct inode){st->st_dev, st->st_ino};
    return 1;
}

/* The stack takes ownership of path only on success. */
static int push_path(struct path_stack *stack, char *path)
{
    if (stack->count == stack->capacity) {
        void *p = grow_array(stack->items, &stack->capacity, sizeof(*stack->items));
        if (p == NULL)
            return -1;
        stack->items = p;
    }
    stack->items[stack->count++] = path;
    return 0;
}

static int scan_directory(const char *path, struct path_stack *stack,
                          struct inode_set *files, int no_tracking,
                          uintmax_t *total)
{
    DIR *dir = opendir(path);
    int status = 0;

    if (dir == NULL) {
        perror(path);
        return 1;
    }
    for (;;) {
        struct dirent *entry;
        struct stat st;
        char *full;

        errno = 0;
        entry = readdir(dir);
        if (entry == NULL) {
            if (errno != 0) {
                perror(path);
                status = 1;
            }
            break;
        }
        if (skip_name(entry->d_name))
            continue;
        full = join_path(path, entry->d_name);
        if (full == NULL) {
            perror(path);
            status = 1;
            break;
        }
        if (lstat(full, &st) < 0) {
            perror(full);
            status = 1;
        } else if (S_ISDIR(st.st_mode)) {
            if (push_path(stack, full) == 0)
                continue;
            perror(full);
            status = 1;
        } else if (S_ISREG(st.st_mode)) {
            int fresh = no_tracking ? 1 : remember_inode(files, &st);
            if (fresh < 0) {
                perror(full);
                status = 1;
            } else if (fresh > 0) {
                if (st.st_size < 0 || (uintmax_t)st.st_size > UINTMAX_MAX - *total) {
                    fprintf(stderr, "%s: logical size overflow\n", full);
                    status = 1;
                } else {
                    *total += (uintmax_t)st.st_size;
                }
            }
        }
        free(full);
    }
    if (closedir(dir) < 0) {
        perror(path);
        status = 1;
    }
    return status;
}

int cmd_mydu(int argc, char **argv)
{
    struct inode_set files = {0}, dirs = {0};
    struct path_stack stack = {0};
    uintmax_t total = 0;
    int no_tracking = argc > 1 && strcmp(argv[1], "-n") == 0;
    int first = 1 + no_tracking, status = 0;
    char *root;
    size_t len;

    if (argc > first + 1 || (argc > first && argv[first][0] == '-')) {
        fprintf(stderr, "Usage: mydu [-n] [directory]\n");
        return 1;
    }
    root = strdup(argc > first ? argv[first] : ".");
    if (root == NULL) {
        perror("mydu: strdup");
        return 1;
    }

    /* A trailing slash can make lstat follow a directory symlink. */
    len = strlen(root);
    while (len > 1 && root[len - 1] == '/')
        root[--len] = '\0';
    if (push_path(&stack, root) < 0) {
        perror(root);
        free(root);
        return 1;
    }

    /* Only one DIR stream is open: scan, close, then visit queued paths. */
    while (stack.count > 0) {
        char *path = stack.items[--stack.count];
        struct stat st;

        if (lstat(path, &st) < 0) {
            perror(path);
            status = 1;
        } else if (!S_ISDIR(st.st_mode)) {
            fprintf(stderr, "%s: not a directory\n", path);
            status = 1;
        } else {
            int fresh = remember_inode(&dirs, &st);
            if (fresh < 0) {
                perror(path);
                status = 1;
            } else if (fresh > 0 &&
                       scan_directory(path, &stack, &files, no_tracking, &total) != 0) {
                status = 1;
            }
        }
        free(path);
    }

    free(stack.items);
    free(files.items);
    free(dirs.items);
    if (total >= 1024 * 1024) {
        if (printf("Total: %" PRIuMAX " bytes (%.2f MiB)\n",
                   total, (double)total / (1024.0 * 1024.0)) < 0)
            status = 1;
    } else {
        if (printf("Total: %" PRIuMAX " bytes (%.2f KiB)\n",
                   total, (double)total / 1024.0) < 0)
            status = 1;
    }
    return status;
}
