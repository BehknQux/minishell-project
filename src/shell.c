#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* TODO: fork + execvp + waitpid. For now just show what was parsed. */
int run_command(struct command *cmd)
{
    int i;

    for (i = 0; i < cmd->argc; i++)
        printf("arg[%d] = %s\n", i, cmd->argv[i]);
    return 0;
}
