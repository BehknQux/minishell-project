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
        } else if (printf("Old mask: %03o\nNew mask: %03o\n",
                          (unsigned)old_mask, (unsigned)mask) < 0 ||
                   printf("Resulting file permissions: %04o\n",
                          (unsigned)(info.st_mode & 0777)) < 0 ||
                   fflush(stdout) == EOF) {
            perror("myumask: stdout");
            status = 1;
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

struct bench_file {
    const char *path;
    int fd;
    struct stat info;
    FILE *stream;
};

static size_t parse_buffer_size(const char *text)
{
    if (strcmp(text, "128") == 0)
        return 128;
    if (strcmp(text, "1024") == 0)
        return 1024;
    if (strcmp(text, "8192") == 0)
        return 8192;
    if (strcmp(text, "65536") == 0)
        return 65536;
    return 0;
}

/* The caller closes the descriptor even if fstat() fails. */
static int open_bench_file(struct bench_file *file, int flags)
{
    do {
        file->fd = open(file->path, flags, 0666);
    } while (file->fd == -1 && errno == EINTR);
    if (file->fd == -1)
        return path_error("mycat_bench: open", file->path);

    while (fstat(file->fd, &file->info) == -1) {
        if (errno != EINTR)
            return path_error("mycat_bench: fstat", file->path);
    }
    if (S_ISDIR(file->info.st_mode)) {
        fprintf(stderr, "mycat_bench: '%s' is a directory\n", file->path);
        return 1;
    }
    return 0;
}

static int attach_stream(struct bench_file *file, const char *mode)
{
    file->stream = fdopen(file->fd, mode);
    if (file->stream == NULL)
        return path_error("mycat_bench: fdopen", file->path);
    return 0;
}

static void close_bench_file(struct bench_file *file, int *status)
{
    /* After a successful fdopen(), fclose() also closes the descriptor. */
    if (file->stream != NULL) {
        if (ferror(file->stream) && *status == 0) {
            fprintf(stderr, "mycat_bench: stream error on '%s'\n", file->path);
            *status = 1;
        }
        if (fclose(file->stream) == EOF)
            *status = path_error("mycat_bench: fclose", file->path);
    } else if (file->fd != -1 && close(file->fd) == -1) {
        *status = path_error("mycat_bench: close", file->path);
    }
}

static int copy_bytewise(const struct bench_file *src,
                         const struct bench_file *dst)
{
    unsigned char c;

    for (;;) {
        ssize_t n = read(src->fd, &c, 1);
        if (n == 0)
            return 0;
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return path_error("mycat_bench: read", src->path);
        }
        /* Retry the same byte if the write was interrupted. */
        do {
            n = write(dst->fd, &c, 1);
        } while (n == -1 && errno == EINTR);
        if (n == 0)
            errno = EIO;
        if (n != 1)
            return path_error("mycat_bench: write", dst->path);
    }
}

static int write_all(int fd, const unsigned char *data, size_t length)
{
    size_t done = 0;

    while (done < length) {
        ssize_t n = write(fd, data + done, length - done);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int copy_buffered(const struct bench_file *src,
                         const struct bench_file *dst,
                         unsigned char *buffer, size_t size)
{
    for (;;) {
        ssize_t n = read(src->fd, buffer, size);
        if (n == 0)
            return 0;
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return path_error("mycat_bench: read", src->path);
        }
        if (write_all(dst->fd, buffer, (size_t)n) == -1)
            return path_error("mycat_bench: write", dst->path);
    }
}

static int copy_characters(const struct bench_file *src,
                           const struct bench_file *dst)
{
    /* int keeps all byte values, including 0xFF, distinct from EOF. */
    int c;

    while ((c = fgetc(src->stream)) != EOF) {
        if (fputc(c, dst->stream) == EOF)
            return path_error("mycat_bench: fputc", dst->path);
    }
    if (ferror(src->stream))
        return path_error("mycat_bench: fgetc", src->path);
    return 0;
}

static int copy_blocks(const struct bench_file *src,
                       const struct bench_file *dst,
                       unsigned char *buffer, size_t size)
{
    for (;;) {
        size_t n = fread(buffer, 1, size, src->stream);
        size_t done = 0;

        if (ferror(src->stream))
            return path_error("mycat_bench: fread", src->path);
        if (n == 0) {
            if (feof(src->stream))
                return 0;
            errno = EIO;
            return path_error("mycat_bench: fread", src->path);
        }
        while (done < n) {
            size_t written = fwrite(buffer + done, 1, n - done, dst->stream);
            if (ferror(dst->stream))
                return path_error("mycat_bench: fwrite", dst->path);
            if (written == 0) {
                errno = EIO;
                return path_error("mycat_bench: fwrite", dst->path);
            }
            done += written;
        }
    }
}

int cmd_mycat_bench(int argc, char **argv)
{
    unsigned char *buffer = NULL;
    size_t size = 0;
    int status = 1;

    if (argc != 5) {
        fprintf(stderr, "Usage: mycat_bench METHOD BUFSIZE src dst\n");
        return 1;
    }
    const char *method = argv[1];
    struct bench_file src = { .path = argv[3], .fd = -1 };
    struct bench_file dst = { .path = argv[4], .fd = -1 };

    /* A and C ignore BUFSIZE. B and D use an explicit copy buffer. */
    if (strcmp(method, "B") == 0 || strcmp(method, "D") == 0) {
        size = parse_buffer_size(argv[2]);
        if (size == 0) {
            fprintf(stderr, "mycat_bench: invalid buffer size '%s' "
                    "(expected 128, 1024, 8192 or 65536)\n", argv[2]);
            return 1;
        }
        buffer = malloc(size);
        if (buffer == NULL)
            return path_error("mycat_bench: malloc", src.path);
    } else if (strcmp(method, "A") != 0 && strcmp(method, "C") != 0) {
        fprintf(stderr, "mycat_bench: invalid method '%s'\n", method);
        return 1;
    }

    /* O_TRUNC would destroy the source if both names refer to the same file. */
    if (open_bench_file(&src, O_RDONLY) ||
        open_bench_file(&dst, O_WRONLY | O_CREAT))
        goto cleanup;
    if (src.info.st_dev == dst.info.st_dev && src.info.st_ino == dst.info.st_ino) {
        fprintf(stderr, "mycat_bench: '%s' and '%s' refer to the same file\n",
                src.path, dst.path);
        goto cleanup;
    }
    /* fdopen() preserves the existing contents until we explicitly truncate. */
    if (strcmp(method, "C") == 0 || strcmp(method, "D") == 0) {
        if (attach_stream(&src, "rb") || attach_stream(&dst, "wb"))
            goto cleanup;
    }
    while (ftruncate(dst.fd, 0) == -1) {
        if (errno != EINTR) {
            path_error("mycat_bench: ftruncate", dst.path);
            goto cleanup;
        }
    }

    if (strcmp(method, "A") == 0)
        status = copy_bytewise(&src, &dst);
    else if (strcmp(method, "B") == 0)
        status = copy_buffered(&src, &dst, buffer, size);
    else if (strcmp(method, "C") == 0)
        status = copy_characters(&src, &dst);
    else
        status = copy_blocks(&src, &dst, buffer, size);

cleanup:
    if (dst.stream != NULL && fflush(dst.stream) == EOF)
        status = path_error("mycat_bench: fflush", dst.path);
    close_bench_file(&dst, &status);
    close_bench_file(&src, &status);
    free(buffer);
    return status;
}
