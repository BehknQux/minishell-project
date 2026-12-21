## Command execution and I/O redirection

*Ahmet Hamza Tok (Student 1)*

### Shell loop and parsing

`main()` in `src/main.c` checks `isatty(STDIN_FILENO)` so the `minishell$ ` prompt is printed only when standard input is a terminal, keeping piped test and benchmark input clean. Each line is read with `getline()`, stripped of its trailing newline, and passed to `parse_line()`. The built-in `exit [status]` is handled in the parent process: it converts an optional argument with `atoi()`, frees the command buffer, and returns that status.

`parse_line()` in `src/shell.c` writes all tokens into a single heap buffer (`cmd->buf`, allocated as `2 * strlen(line) + 2` bytes). Single and double quotes preserve spaces and operator characters and produce a single word even when empty (such as `''`). Unquoted `<` and `>` start a redirection operator; if the preceding characters in the token are all unquoted digits, they become the operator's file descriptor (for example, `2>` sets descriptor `2`), whereas `file>x` or `''>x` ends the word first. Syntax errors return `-1` and set the shell status to `2` without terminating the shell. Fixed limits are `MAX_ARGS` (64), `MAX_REDIRS` (16), and `MAX_FD` (255). Unsupported shell syntax—pipes, `&&`, variable expansion, and `cd`—is not implemented.

### Process creation and exit codes

`run_command()` flushes `stdout` before calling `fork()` so the child does not inherit buffered output. In the parent, `waitpid()` retries automatically on `EINTR`. The return status is `WEXITSTATUS(status)` for normal termination, `128 + WTERMSIG(status)` if terminated by a signal, or `1` on `fork()`/`waitpid()` failure.

In the child, `apply_redirections()` runs before command dispatch. The nine built-in commands (`myls`, `mydu`, `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myumask`, `myunlink`, `mycat_bench`) execute inside the forked child and terminate with `_exit()` so the parent's shared `stdin` offset is not disturbed.

If `fflush(stdout)` returns `EOF` and the built-in returned `0`, the exit status is changed to `1` so write errors (such as writing to `/dev/full`) do not report success. External commands use `execvp()`: `ENOENT` prints `command not found` and exits with `127`, while any other failure prints `strerror(errno)` and exits with `126`.

### Redirections

The shell supports `<` (`REDIR_IN`), `>` (`REDIR_OUT`), `>>` (`REDIR_APPEND`), `2>`, `2>&1`, and the general forms `N>file`, `N>>file`, `N<file`, and `N>&M`. `open_target()` in `src/redirection.c` opens files with `O_RDONLY` for input, `O_WRONLY | O_CREAT | O_TRUNC` for output truncation, and `O_WRONLY | O_CREAT | O_APPEND` for append, using mode `0666` (subject to the process `umask`).

`apply_redirections()` iterates through the recorded array strictly left to right. For file redirections it calls `open()`, uses `dup2(fd, r[i].fd)` when `fd != r[i].fd`, and closes the temporary descriptor. For `N>&M` it calls `dup2(target_fd, fd)` directly. File descriptors above `MAX_FD` (255) and non-digit targets after `>&` are rejected during parsing; `open()` and `dup2()` failures print a diagnostic to `stderr` and cause the child to exit with `1`.

### E1 / RQ1: redirection order

> RQ1: How does the order in which redirection operators are applied affect the targets of standard output and standard error?
>
> H4: The outputs of `command > file 2>&1` and `command 2>&1 > file` are directed to different targets; the result depends on redirections being applied from left to right.

`tests/e1_redirection.sh` ran `sh -c 'echo OUT; echo ERR >&2'` through `minishell` across nine redirection combinations, capturing terminal stdout, terminal stderr, `f1`, and `f2` ([results table](../results/e1_redirection.md)).

**Table E1.** Output destinations for each redirection sequence (from `doc/results/e1_redirection.md`, generated 2026-12-20).

| # | Redirections | Terminal stdout | Terminal stderr | f1 | f2 |
|---|---|---|---|---|---|
| 1 | `(none)` | OUT | ERR | - | - |
| 2 | `> f1` | (empty) | ERR | OUT | - |
| 3 | `2> f1` | OUT | (empty) | ERR | - |
| 4 | `> f1 2>&1` | (empty) | (empty) | OUT ERR | - |
| 5 | `2>&1 > f1` | ERR | (empty) | OUT | - |
| 6 | `> f1 2> f2` | (empty) | (empty) | OUT | ERR |
| 7 | `2> f1 >&2` | (empty) | (empty) | OUT ERR | - |
| 8 | `> f1 > f2` | (empty) | ERR | (empty) | OUT |
| 9 | `>> f1 2>&1` | (empty) | (empty) | OUT ERR | - |

Rows 4 and 5 show the ordering rule directly: in row 4 (`> f1 2>&1`), descriptor `1` already points to `f1` when `dup2(1, 2)` runs, so both streams go to `f1`. In row 5 (`2>&1 > f1`), `dup2(1, 2)` copies the original terminal stdout to descriptor `2`, and the later `> f1` only changes descriptor `1`; `ERR` therefore still goes to terminal stdout.

In row 7 (`2> f1 >&2`), descriptor `2` is redirected to `f1` first and then `1` is duplicated onto `2`, sending both streams to `f1`. In row 8 (`> f1 > f2`), `f1` is still created and truncated by the first operator, then left `(empty)` when the second operator redirects descriptor `1` to `f2`. **H4 is supported.**

### Testing

`tests/test_shell.sh` contains 24 checks covering external execution and waiting, `>`/`>>`/`<`, `2>`, `2>&1` ordering, arbitrary descriptors (`3>`, `9>`), quoting, operators without spaces, empty lines, error recovery, and `exit` status. It also includes regression checks for an empty quoted argument right before a redirection (`printf '[%s]\n' a ''>log.txt`) and for a built-in writing to `/dev/full` returning a non-zero status.

The suite runs through `make test` alongside the other module tests. `Makefile` compiles all C sources with `-std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L -Iinclude`, building without warnings.

### Limitations

The shell does not support pipes, `cd`, or variable expansion, and it installs no signal handlers so `Ctrl+C` (`SIGINT`) terminates the shell process.
