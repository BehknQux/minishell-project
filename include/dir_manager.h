#ifndef DIR_MANAGER_H
#define DIR_MANAGER_H

/* Built-in commands of Student 2. They run in the child process after the
   redirections are applied, so normal output goes to stdout and errors to stderr.
   Return 0 on success, non-zero on error. Do not call exit(). */

int cmd_myls(int argc, char **argv);   /* myls -F [directory]      */
int cmd_mydu(int argc, char **argv);   /* mydu [-n] [directory]    */

#endif
