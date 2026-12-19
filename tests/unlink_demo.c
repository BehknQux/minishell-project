#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int write_all(int fd, const char *data, size_t length)
{
    size_t done = 0;

    while (done < length) {
        ssize_t n = write(fd, data + done, length - done);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            perror("write");
            return -1;
        }
        if (n == 0) {
            fprintf(stderr, "write() made no progress.\n");
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int read_exact(int fd, char *data, size_t length)
{
    size_t done = 0;

    while (done < length) {
        ssize_t n = read(fd, data + done, length - done);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            return -1;
        }
        if (n == 0) {
            fprintf(stderr, "Unexpected end of file.\n");
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int demonstrate(const char *path)
{
    const char payload[] = "This file is still readable after unlink().";
    const size_t length = sizeof payload - 1;
    char recovered[sizeof payload];
    struct stat before, after;
    int status = EXIT_FAILURE;
    int has_name = 1;
    int fd = open(path, O_CREAT | O_EXCL | O_RDWR, 0600);

    if (fd == -1) {
        perror("open");
        return EXIT_FAILURE;
    }
    printf("Created %s with fd %d.\n", path, fd);
    if (write_all(fd, payload, length) == -1)
        goto cleanup;
    printf("Wrote %zu bytes.\n", length);

    if (fstat(fd, &before) == -1) {
        perror("fstat before unlink");
        goto cleanup;
    }
    printf("Before unlink(), inode=%ju, link count=%ju\n",
           (uintmax_t)before.st_ino, (uintmax_t)before.st_nlink);
    if (before.st_nlink != 1) {
        fprintf(stderr, "Expected exactly one hard link.\n");
        goto cleanup;
    }

    if (unlink(path) == -1) {
        perror("unlink");
        goto cleanup;
    }
    has_name = 0;
    printf("Removed the directory entry while keeping fd %d open.\n", fd);
    if (stat(path, &after) == 0) {
        fprintf(stderr, "The original path still exists.\n");
        goto cleanup;
    }
    if (errno != ENOENT) {
        perror("stat after unlink");
        goto cleanup;
    }
    puts("stat() failed with ENOENT as expected.");

    if (fstat(fd, &after) == -1) {
        perror("fstat after unlink");
        goto cleanup;
    }
    printf("After unlink(), inode=%ju, link count=%ju\n",
           (uintmax_t)after.st_ino, (uintmax_t)after.st_nlink);
    if (after.st_dev != before.st_dev || after.st_ino != before.st_ino ||
        after.st_nlink != 0) {
        fprintf(stderr, "Expected the same file with zero hard links.\n");
        goto cleanup;
    }

    /* write() left the file offset at the end of the payload. */
    if (lseek(fd, 0, SEEK_SET) == -1) {
        perror("lseek");
        goto cleanup;
    }
    printf("Rewound fd %d to offset 0.\n", fd);
    if (read_exact(fd, recovered, length) == -1)
        goto cleanup;
    if (after.st_size != (off_t)length || memcmp(recovered, payload, length) != 0) {
        fprintf(stderr, "The recovered data differs from the original.\n");
        goto cleanup;
    }
    recovered[length] = '\0';
    printf("Recovered \"%s\" (%zu bytes, exact match).\n", recovered, length);
    status = EXIT_SUCCESS;

cleanup:
    if (close(fd) == -1) {
        perror("close");
        status = EXIT_FAILURE;
    } else {
        printf("Closed fd %d.\n", fd);
    }
    /* Only remove the name if an earlier step failed before unlink(). */
    if (has_name && unlink(path) == -1) {
        perror("cleanup unlink");
        status = EXIT_FAILURE;
    }
    return status;
}

int main(void)
{
    char dir[] = "/tmp/unlink-demo-XXXXXX";
    char path[sizeof dir + sizeof "/message.txt"];
    int status = EXIT_FAILURE;
    mode_t old_mask = umask(0077);

    if (mkdtemp(dir) == NULL) {
        perror("mkdtemp");
    } else {
        printf("Created temporary directory %s.\n", dir);
        snprintf(path, sizeof path, "%s/message.txt", dir);
        status = demonstrate(path);
        if (rmdir(dir) == -1) {
            perror("rmdir");
            status = EXIT_FAILURE;
        } else {
            puts("Removed the temporary directory.");
        }
    }
    umask(old_mask);

    if (status == EXIT_SUCCESS) {
        puts("The filesystem is expected to reclaim storage after the last reference disappears.");
        puts("PASS: unlink_open_fd");
    } else {
        fprintf(stderr, "FAIL: unlink_open_fd\n");
    }
    return status;
}
