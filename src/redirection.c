#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "redirection.h"

static int open_target(const struct redirection *r)
{
    int flags;

    if (r->type == REDIR_IN)
        flags = O_RDONLY;
    else if (r->type == REDIR_APPEND)
        flags = O_WRONLY | O_CREAT | O_APPEND;
    else
        flags = O_WRONLY | O_CREAT | O_TRUNC;

    return open(r->path, flags, 0666);
}

int apply_redirections(const struct redirection *r, int n)
{
    int i;

    /* left to right: "> f 2>&1" and "2>&1 > f" give different results */
    for (i = 0; i < n; i++) {
        int fd;

        if (r[i].type == REDIR_DUP) {
            if (dup2(r[i].target_fd, r[i].fd) < 0) {
                fprintf(stderr, "minishell: %d>&%d: %s\n",
                        r[i].fd, r[i].target_fd, strerror(errno));
                return -1;
            }
            continue;
        }

        fd = open_target(&r[i]);
        if (fd < 0) {
            fprintf(stderr, "minishell: %s: %s\n", r[i].path, strerror(errno));
            return -1;
        }
        if (fd != r[i].fd) {
            if (dup2(fd, r[i].fd) < 0) {
                fprintf(stderr, "minishell: dup2: %s\n", strerror(errno));
                close(fd);
                return -1;
            }
            close(fd);
        }
    }
    return 0;
}
