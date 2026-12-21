# Mini-Shell and File System Analysis Tool

System Programming, Term Project 2 (Sakarya University, 2026-2027 Fall).
A small shell written in C for Linux/POSIX, with built-in commands for
directory analysis, file/link operations and a copy benchmark.

| Student | Number | Module |
|---|---|---|
| Ahmet Hamza Tok | b221202050 | Student 1: shell, redirections, E1 |
| Buse Selin Yaman | b221202008 | Student 2: `myls`, `mydu`, E2/E3 |
| Büşranur Alaftargil | b211202056 | Student 3: file operations, copy benchmark, E4 |

## Build

```
make            # builds ./minishell (gcc, -Wall -Wextra -Wpedantic)
make test       # builds and runs tests/test_suite.sh
make clean
```

## Usage

```
./minishell
minishell$ ls -l > out.txt
minishell$ cat < out.txt
minishell$ sh -c 'echo OUT; echo ERR >&2' > all.txt 2>&1
minishell$ exit
```

The prompt is only printed when the input is a terminal, so commands can
also be piped in: `echo "myls -F src" | ./minishell`.

Supported syntax:

- one command per line, arguments split on spaces
- `'single'` and `"double"` quotes keep spaces inside one argument
- redirections `>`, `>>`, `<`, `2>`, `2>&1` and the general forms `N>`, `N>&M`
- redirections are applied from left to right, so `> f 2>&1` and
  `2>&1 > f` give different results (see E1)
- `exit [status]`

Pipes (`|`), `&&`, background jobs, variables and `cd` are not supported.

## Built-in commands

| Command | Description |
|---|---|
| `myls -F [dir]` | sorted listing, adds `/` dir, `@` symlink, `*` executable |
| `mydu [-n] [dir]` | total logical size of regular files; hard links counted once, `-n` turns this off |
| `mylink src dst` | hard link (`link`) |
| `mysymlink target name` | symbolic link (`symlink`) |
| `myreadlink name` | prints the target of a symbolic link (`readlink`) |
| `mychmod mode file` | octal mode, e.g. `mychmod 644 f` |
| `myumask mask` | shows the permissions a new file gets with this mask |
| `myunlink file` | removes a directory entry (`unlink`) |
| `mycat_bench METHOD BUFSIZE src dst` | copy with method A/B/C/D (see E4) |

Built-ins run in the child process after the redirections, so their output
can be redirected like any other command.

## Project structure

```
Makefile
include/        shell.h, redirection.h, dir_manager.h, file_ops.h
src/            main.c, shell.c, redirection.c   (Student 1)
                dir_manager.c                     (Student 2)
                file_ops.c                        (Student 3)
tests/          test_suite.sh, test_shell.sh, test_dir.sh, test_fileops.sh,
                unlink_demo.c, e1_redirection.sh, bench_dir.sh, bench.sh
doc/            Project_Report.pdf, sections/, results/
```

## Tests and experiments

| What | How to run | Output |
|---|---|---|
| All tests | `make test` | PASS/FAIL per check |
| unlink with an open fd | `make unlink_demo && ./tests/unlink_demo` | |
| E1 redirection order | `bash tests/e1_redirection.sh` | `doc/results/e1_redirection.md` |
| E2/E3 directory benchmark | `bash tests/bench_dir.sh` | `doc/results/e2_*.csv`, `e3_*.csv` |
| E4 copy benchmark | `bash tests/bench.sh` (`--help` for options) | `doc/results/e4_*.csv`, `e4_chart.png` |

Tests create their files in a temporary directory and remove it at the end.
Run them as a normal user; some permission checks are skipped as root.
