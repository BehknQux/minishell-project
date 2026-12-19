#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "shell.h"
#include "dir_manager.h"
#include "file_ops.h"

#define MAX_FD 255

struct builtin {
    const char *name;
    int (*func)(int argc, char **argv);
};

static const struct builtin builtins[] = {
    { "myls",        cmd_myls },
    { "mydu",        cmd_mydu },
    { "mylink",      cmd_mylink },
    { "mysymlink",   cmd_mysymlink },
    { "myreadlink",  cmd_myreadlink },
    { "mychmod",     cmd_mychmod },
    { "myumask",     cmd_myumask },
    { "myunlink",    cmd_myunlink },
    { "mycat_bench", cmd_mycat_bench },
};

static const struct builtin *find_builtin(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++)
        if (strcmp(builtins[i].name, name) == 0)
            return &builtins[i];
    return NULL;
}

static int all_digits(const char *s)
{
    for (; *s; s++)
        if (!isdigit((unsigned char)*s))
            return 0;
    return 1;
}

/* Reads one operator (<, >, >>, >&M) starting at *pp.
   fd_text holds the digits typed right before it, e.g. "2" in "2>", or "". */
static int read_operator(const char **pp, const char *fd_text, struct redirection *r)
{
    const char *p = *pp;

    r->path = NULL;
    r->target_fd = -1;

    if (*p == '<') {
        r->type = REDIR_IN;
        r->fd = 0;
        p++;
    } else {
        r->fd = 1;
        p++;
        if (*p == '>') {
            r->type = REDIR_APPEND;
            p++;
        } else if (*p == '&') {
            p++;
            if (!isdigit((unsigned char)*p)) {
                fprintf(stderr, "minishell: syntax error near '>&'\n");
                return -1;
            }
            r->type = REDIR_DUP;
            r->target_fd = 0;
            while (isdigit((unsigned char)*p)) {
                r->target_fd = r->target_fd * 10 + (*p - '0');
                if (r->target_fd > MAX_FD) {
                    fprintf(stderr, "minishell: bad file descriptor in '>&'\n");
                    return -1;
                }
                p++;
            }
        } else {
            r->type = REDIR_OUT;
        }
    }

    if (fd_text[0] != '\0') {
        if (strlen(fd_text) > 3 || atoi(fd_text) > MAX_FD) {
            fprintf(stderr, "minishell: bad file descriptor '%s'\n", fd_text);
            return -1;
        }
        r->fd = atoi(fd_text);
    }

    *pp = p;
    return 0;
}

static int add_arg(struct command *cmd, char *word)
{
    if (cmd->argc == MAX_ARGS) {
        fprintf(stderr, "minishell: too many arguments\n");
        return -1;
    }
    cmd->argv[cmd->argc++] = word;
    cmd->argv[cmd->argc] = NULL;
    return 0;
}

/* The caller must call free_command() after this, even when it fails. */
int parse_line(const char *line, struct command *cmd)
{
    const char *p = line;
    char *w;
    struct redirection *pending = NULL;   /* redirection still waiting for its file name */

    memset(cmd, 0, sizeof(*cmd));
    /* every input char is copied at most once, plus one '\0' per word */
    cmd->buf = malloc(2 * strlen(line) + 2);
    if (cmd->buf == NULL) {
        perror("minishell: malloc");
        return -1;
    }
    w = cmd->buf;

    for (;;) {
        char *word;
        int quoted = 0;
        int is_op = 0;

        while (isspace((unsigned char)*p))
            p++;
        if (*p == '\0')
            break;

        word = w;
        while (*p != '\0' && !isspace((unsigned char)*p)) {
            if (*p == '\'' || *p == '"') {
                char q = *p++;

                quoted = 1;
                while (*p != '\0' && *p != q)
                    *w++ = *p++;
                if (*p != q) {
                    fprintf(stderr, "minishell: syntax error: missing closing quote\n");
                    return -1;
                }
                p++;
            } else if (*p == '<' || *p == '>') {
                struct redirection *r;

                *w = '\0';
                /* "file>x" and "''>x" end the word; "2>x" makes 2 part of the operator */
                if (quoted || (w != word && !all_digits(word)))
                    break;
                if (pending != NULL) {
                    fprintf(stderr, "minishell: syntax error: missing file name after redirection\n");
                    return -1;
                }
                if (cmd->nredirs == MAX_REDIRS) {
                    fprintf(stderr, "minishell: too many redirections\n");
                    return -1;
                }
                r = &cmd->redirs[cmd->nredirs++];
                if (read_operator(&p, word, r) < 0)
                    return -1;
                if (r->type != REDIR_DUP)
                    pending = r;
                w = word;
                is_op = 1;
                break;
            } else {
                *w++ = *p++;
            }
        }
        if (is_op)
            continue;

        *w++ = '\0';
        if (pending != NULL) {
            pending->path = word;
            pending = NULL;
        } else if (add_arg(cmd, word) < 0) {
            return -1;
        }
    }

    if (pending != NULL) {
        fprintf(stderr, "minishell: syntax error: missing file name after redirection\n");
        return -1;
    }
    if (cmd->argc == 0) {
        if (cmd->nredirs > 0) {
            fprintf(stderr, "minishell: syntax error: missing command\n");
            return -1;
        }
        return 1;
    }
    return 0;
}

void free_command(struct command *cmd)
{
    free(cmd->buf);
    cmd->buf = NULL;
}

int run_command(struct command *cmd)
{
    pid_t pid;
    int status;

    fflush(stdout);   /* the child must not inherit unwritten output */
    pid = fork();
    if (pid < 0) {
        perror("minishell: fork");
        return 1;
    }

    if (pid == 0) {
        const struct builtin *b;

        if (apply_redirections(cmd->redirs, cmd->nredirs) < 0)
            _exit(1);

        b = find_builtin(cmd->argv[0]);
        if (b != NULL) {
            int ret = b->func(cmd->argc, cmd->argv);

            /* a failed write (e.g. to /dev/full) must not look like success */
            if (fflush(stdout) == EOF && ret == 0)
                ret = 1;
            fflush(stderr);
            /* _exit, not exit: exit() could move the shared stdin offset of the parent */
            _exit(ret);
        }

        execvp(cmd->argv[0], cmd->argv);
        if (errno == ENOENT) {
            fprintf(stderr, "minishell: %s: command not found\n", cmd->argv[0]);
            _exit(127);
        }
        fprintf(stderr, "minishell: %s: %s\n", cmd->argv[0], strerror(errno));
        _exit(126);
    }

    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            perror("minishell: waitpid");
            return 1;
        }
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}
