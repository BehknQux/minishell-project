#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "file_ops.h"

int cmd_mylink(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mylink source target\n");
        return 1;
    }
    if (link(argv[1], argv[2]) == -1) {
        fprintf(stderr, "mylink: '%s' -> '%s': %s\n",
                argv[1], argv[2], strerror(errno));
        return 1;
    }
    return 0;
}

int cmd_mysymlink(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mysymlink target link_name\n");
        return 1;
    }
    if (symlink(argv[1], argv[2]) == -1) {
        fprintf(stderr, "mysymlink: '%s' -> '%s': %s\n",
                argv[2], argv[1], strerror(errno));
        return 1;
    }
    return 0;
}

int cmd_myreadlink(int argc, char **argv)
{
    size_t size = 128;

    if (argc != 2) {
        fprintf(stderr, "Usage: myreadlink link_name\n");
        return 1;
    }
    for (;;) {
        char *target = malloc(size);
        ssize_t n;

        if (target == NULL) {
            perror("myreadlink: malloc");
            return 1;
        }
        n = readlink(argv[1], target, size);
        if (n == -1) {
            fprintf(stderr, "myreadlink: '%s': %s\n", argv[1], strerror(errno));
            free(target);
            return 1;
        }
        /* A full buffer may mean truncation. readlink adds no terminator. */
        if ((size_t)n < size) {
            target[n] = '\0';
            int result = puts(target);
            free(target);
            return result == EOF;
        }
        free(target);
        if (size > SSIZE_MAX / 2) {
            fprintf(stderr, "myreadlink: '%s': target too long\n", argv[1]);
            return 1;
        }
        size *= 2;
    }
}

int cmd_mychmod(int argc, char **argv)
{
    (void)argc;
    fprintf(stderr, "%s: not implemented yet\n", argv[0]);
    return 1;
}

int cmd_myumask(int argc, char **argv)
{
    (void)argc;
    fprintf(stderr, "%s: not implemented yet\n", argv[0]);
    return 1;
}

int cmd_myunlink(int argc, char **argv)
{
    (void)argc;
    fprintf(stderr, "%s: not implemented yet\n", argv[0]);
    return 1;
}

int cmd_mycat_bench(int argc, char **argv)
{
    (void)argc;
    fprintf(stderr, "%s: not implemented yet\n", argv[0]);
    return 1;
}
