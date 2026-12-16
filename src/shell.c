#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "shell.h"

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

/* Splits the line into words. Text inside '...' or "..." stays one word.
   Redirections will be added later.
   The caller must call free_command() after this, even when it fails. */
int parse_line(const char *line, struct command *cmd)
{
    const char *p = line;
    char *w;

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

        while (isspace((unsigned char)*p))
            p++;
        if (*p == '\0')
            break;

        word = w;
        while (*p != '\0' && !isspace((unsigned char)*p)) {
            if (*p == '\'' || *p == '"') {
                char q = *p++;

                while (*p != '\0' && *p != q)
                    *w++ = *p++;
                if (*p != q) {
                    fprintf(stderr, "minishell: syntax error: missing closing quote\n");
                    return -1;
                }
                p++;
            } else {
                *w++ = *p++;
            }
        }
        *w++ = '\0';
        if (add_arg(cmd, word) < 0)
            return -1;
    }

    return cmd->argc == 0 ? 1 : 0;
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
