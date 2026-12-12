#ifndef FILE_OPS_H
#define FILE_OPS_H

/* Built-in commands of Student 3. They run in the child process after the
   redirections are applied, so normal output goes to stdout and errors to stderr.
   Return 0 on success, non-zero on error. Do not call exit(). */

int cmd_mylink(int argc, char **argv);       /* mylink source target              */
int cmd_mysymlink(int argc, char **argv);    /* mysymlink target link_name        */
int cmd_myreadlink(int argc, char **argv);   /* myreadlink link_name              */
int cmd_mychmod(int argc, char **argv);      /* mychmod mode file                 */
int cmd_myumask(int argc, char **argv);      /* myumask mask                      */
int cmd_myunlink(int argc, char **argv);     /* myunlink file                     */
int cmd_mycat_bench(int argc, char **argv);  /* mycat_bench METHOD BUFSIZE src dst */

#endif
