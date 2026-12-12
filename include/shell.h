#ifndef SHELL_H
#define SHELL_H

#include "redirection.h"

#define MAX_ARGS   64
#define MAX_REDIRS 16

struct command {
    char *argv[MAX_ARGS + 1];               /* NULL terminated, ready for execvp */
    int argc;
    struct redirection redirs[MAX_REDIRS];  /* kept in the order they were typed */
    int nredirs;
    char *buf;                              /* all token strings live here */
};

/* Returns 0 on success, 1 for an empty line, -1 on a syntax error. */
int parse_line(const char *line, struct command *cmd);
void free_command(struct command *cmd);

/* Runs the command in a child process and returns its exit status. */
int run_command(struct command *cmd);

#endif
