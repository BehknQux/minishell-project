#ifndef REDIRECTION_H
#define REDIRECTION_H

enum redir_type {
    REDIR_OUT,     /* N>  file  (default N = 1) */
    REDIR_APPEND,  /* N>> file  (default N = 1) */
    REDIR_IN,      /* N<  file  (default N = 0) */
    REDIR_DUP      /* N>&M      (default N = 1), e.g. 2>&1 */
};

struct redirection {
    enum redir_type type;
    int fd;          /* the descriptor being redirected */
    int target_fd;   /* only for REDIR_DUP */
    char *path;      /* only for file redirections */
};

/* Called in the child before execvp. Applies the list from left to right.
   Returns 0 on success, -1 on error (message already printed). */
int apply_redirections(const struct redirection *r, int n);

#endif
