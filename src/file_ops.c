#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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

static int parse_octal(const char *text, long max, mode_t *mode)
{
    char *end;
    long value;

    /* strtol also accepts leading whitespace and signs. */
    if (text[0] < '0' || text[0] > '7')
        return -1;
    errno = 0;
    value = strtol(text, &end, 8);
    if (errno == ERANGE || *end != '\0' || value > max)
        return -1;
    *mode = (mode_t)value;
    return 0;
}

static int path_error(const char *operation, const char *path)
{
    fprintf(stderr, "%s: '%s': %s\n", operation, path, strerror(errno));
    return 1;
}

int cmd_mychmod(int argc, char **argv)
{
    mode_t mode;

    if (argc != 3) {
        fprintf(stderr, "Usage: mychmod mode file\n");
        return 1;
    }
    if (parse_octal(argv[1], 07777, &mode) == -1) {
        fprintf(stderr, "mychmod: invalid mode '%s' for '%s'\n", argv[1], argv[2]);
        return 1;
    }
    if (chmod(argv[2], mode) == -1)
        return path_error("mychmod", argv[2]);
    return 0;
}

int cmd_myumask(int argc, char **argv)
{
    char dir[] = "/tmp/minishell-umask-XXXXXX";
    char path[sizeof dir + sizeof "/file"];
    mode_t mask, old_mask;
    struct stat info;
    int fd, status = 0;

    if (argc != 2) {
        fprintf(stderr, "Usage: myumask mask\n");
        return 1;
    }
    if (parse_octal(argv[1], 0777, &mask) == -1) {
        fprintf(stderr, "myumask: invalid mask '%s'\n", argv[1]);
        return 1;
    }

    /* Keep the directory private and accessible even with a mask of 0777. */
    old_mask = umask(0077);
    if (mkdtemp(dir) == NULL) {
        perror("myumask: mkdtemp");
        umask(old_mask);
        return 1;
    }
    snprintf(path, sizeof path, "%s/file", dir);
    umask(mask);
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd == -1)
        status = path_error("myumask: open", path);
    umask(old_mask);

    if (fd != -1) {
        if (stat(path, &info) == -1) {
            status = path_error("myumask: stat", path);
        } else {
            printf("Old mask: %03o\nNew mask: %03o\n",
                   (unsigned)old_mask, (unsigned)mask);
            printf("Resulting file permissions: %04o\n",
                   (unsigned)(info.st_mode & 0777));
        }
        if (close(fd) == -1)
            status = path_error("myumask: close", path);
        if (unlink(path) == -1)
            status = path_error("myumask: unlink", path);
    }
    if (rmdir(dir) == -1)
        status = path_error("myumask: rmdir", dir);
    return status;
}

int cmd_myunlink(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: myunlink file\n");
        return 1;
    }
    if (unlink(argv[1]) == -1)
        return path_error("myunlink", argv[1]);
    return 0;
}

int cmd_mycat_bench(int argc, char **argv)
{
    (void)argc;
    fprintf(stderr, "%s: not implemented yet\n", argv[0]);
    return 1;
}
