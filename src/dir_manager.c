#include "dir_manager.h"

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct listing {
    char *name;
    char suffix;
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

int cmd_mydu(int argc, char **argv)
{
    (void)argc;
    fprintf(stderr, "%s: not implemented yet\n", argv[0]);
    return 1;
}
