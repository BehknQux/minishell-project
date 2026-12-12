#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include "shell.h"

int main(void)
{
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    int status = 0;
    /* no prompt when commands come from a pipe or file (tests, benchmark) */
    int interactive = isatty(STDIN_FILENO);

    for (;;) {
        struct command cmd;
        int r;

        if (interactive) {
            printf("minishell$ ");
            fflush(stdout);
        }
        n = getline(&line, &cap, stdin);
        if (n < 0) {
            if (interactive)
                putchar('\n');
            break;
        }
        if (n > 0 && line[n - 1] == '\n')
            line[n - 1] = '\0';

        r = parse_line(line, &cmd);
        if (r == 0) {
            if (strcmp(cmd.argv[0], "exit") == 0) {
                if (cmd.argc > 1)
                    status = atoi(cmd.argv[1]);
                free_command(&cmd);
                break;
            }
            status = run_command(&cmd);
        } else if (r < 0) {
            status = 2;
        }
        free_command(&cmd);
    }

    free(line);
    return status;
}
