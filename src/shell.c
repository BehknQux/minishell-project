#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shell.h"

/* First version: only splits the line on whitespace.
   Quotes and redirections will be added later. */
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
        while (isspace((unsigned char)*p))
            p++;
        if (*p == '\0')
            break;

        if (cmd->argc == MAX_ARGS) {
            fprintf(stderr, "minishell: too many arguments\n");
            return -1;
        }
        cmd->argv[cmd->argc++] = w;
        while (*p != '\0' && !isspace((unsigned char)*p))
            *w++ = *p++;
        *w++ = '\0';
    }
    cmd->argv[cmd->argc] = NULL;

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
