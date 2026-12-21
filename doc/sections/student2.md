## Directory and inode analysis

*Buse Selin Yaman (Student 2)*

### Design and correctness

`myls -F [directory]` uses `opendir/readdir/closedir` and calls `lstat` on each entry, excluding `.` and `..`. It copies names using `strdup` and sorts the original names with `qsort` and `strcmp` before printing the type suffix: `/` for a directory, `@` for a symbolic link (including dangling links), `*` for a regular file with any execute bit, and no suffix otherwise. Unlike `stat`, `lstat` identifies the link itself.

`mydu [-n] [directory]` sums only regular-file `st_size` values, not allocated blocks. Separate dynamic arrays store regular-file and directory (device, inode) pairs; an already-seen regular inode contributes no additional bytes. `-n` skips only regular-file tracking. A dynamic stack holds pending directory paths. Each scan closes its DIR stream before another starts, so at most one is open, regardless of depth. Links encountered in the tree are not followed. Allocation, metadata, directory read/open and close failures are reported on stderr with the path; traversal continues when possible, returns nonzero and may print a partial total. Both built-ins default to the current directory and release owned memory.

The directory test script passed 19/19 checks through the integrated shell, including exact sorted output, nested and hard-linked files, dangling links, sparse logical size, output redirection, inaccessible directories and a 41-directory chain with a descriptor limit of 16. GCC 14.2 compiled the directory module with the specified flags and `-Werror -fanalyzer` without diagnostics.

### E2 / RQ2: file count and directory depth

The independent variables were regular-file count (100, 1,000, 10,000) and depth (1, 5, 20; root is level 1). Each tree was a chain with files distributed round-robin across levels, each 64 bytes, no hard links or symlinks. The same build, hardware, filesystem and data per configuration were retained for three consecutive runs. We verified counts with `find` before timing; generation and verification were not timed.

Measurements (21 December 2026, main snapshot dc3bef9): Debian 13, Linux 6.18.64, ext4, Intel Xeon Platinum 8573C, GCC 14.2.0; shared execution environment. The generator `bash tests/bench_dir.sh` prefers `/usr/bin/time -q -f '%e,%U,%S'`. GNU time was unavailable here, so we used Bash's time keyword to time the pipeline:

```bash
TIMEFORMAT='%3R,%3U,%3S'
{ time printf '%s\n' "mydu \"$tree\"" | ./minishell >out 2>err; } 2>timing
```

This includes input, shell startup, fork/wait, traversal and output. Times are in seconds; caches were not cleared. See [raw E2 runs](../results/e2_raw.csv), [means](../results/e2_summary.csv) and [environment](../results/e2_environment.csv).

**Table E2.** Arithmetic means over three runs per configuration, with error count summed over all runs.

| Files | Depth / dirs | Real (s) | User (s) | System (s) | Errors |
|---:|---:|---:|---:|---:|---:|
| 100 | 1 | 0.0020 | 0.0020 | 0.0000 | 0 |
| 100 | 5 | 0.0020 | 0.0020 | 0.0003 | 0 |
| 100 | 20 | 0.0020 | 0.0020 | 0.0000 | 0 |
| 1,000 | 1 | 0.0067 | 0.0037 | 0.0033 | 0 |
| 1,000 | 5 | 0.0050 | 0.0037 | 0.0017 | 0 |
| 1,000 | 20 | 0.0067 | 0.0023 | 0.0043 | 0 |
| 10,000 | 1 | 0.1523 | 0.1390 | 0.0133 | 0 |
| 10,000 | 5 | 0.1563 | 0.1443 | 0.0123 | 0 |
| 10,000 | 20 | 0.1363 | 0.1257 | 0.0107 | 0 |

```text
Files     depth    Mean real time (ms)
100          1    ▎  2.0
             5    ▎  2.0
            20    ▎  2.0
1,000        1    ▋  6.7
             5    ▌  5.0
            20    ▋  6.7
10,000       1    ███████████████▎  152.3
             5    ███████████████▋  156.3
            20    █████████████▋  136.3
                  1 full block = 10 ms
```
*Figure E2. Mean elapsed time by file count and depth (milliseconds; partial blocks approximate).*

All 27 runs matched expected totals (6,400, 64,000 and 640,000 bytes). At depth 1, increasing files from 1,000 to 10,000 increased mean real time from 6.7 to 152.3 ms (about 23 times); the linear inode lookup can approach quadratic comparisons. Depth alone did not show a monotonic effect at fixed count: at 10,000 files the means were 152.3, 156.3 and 136.3 ms. Different path lengths, directory layout and scheduling may contribute to variability. The 10,000-file runs ranged from 122 to 169 ms. No traversal errors occurred.

### E3 / RQ3: hard-link effect (H3)

We created three files (1,024, 2,048 and 4,096 bytes), then added one hard link to each in the same tree. A symlink was present in both conditions. The independent variable was regular-file inode tracking; the outcome was logical bytes compared with the unique-inode sum (7,168 bytes). Each scenario and mode ran three times under the same conditions as E2.

**Table E3.** Exact totals in bytes; three identical results per row.

| Tree (regular entries) | Tracking | Observed | Correct unique sum | Deviation |
|---|---|---:|---:|---:|
| Without links (3) | On | 7,168 | 7,168 | 0% |
| Without links (3) | Off | 7,168 | 7,168 | 0% |
| With links (6) | On | 7,168 | 7,168 | 0% |
| With links (6) | Off | 14,336 | 7,168 | +100% |

The disabled-mode prediction on the linked tree was 14,336 bytes (twice the unique sum). All 12 runs matched their mode's expected value with zero errors ([E3 raw](../results/e3_raw.csv), [summary](../results/e3_summary.csv)). **H3 is supported** for this tree: the extra names refer to the same data, and without tracking each contributes its full logical size.

**Limitations.** Timing is specific to this system; three repetitions and millisecond resolution cannot reliably distinguish the smallest cases. Warm caches and fixed run order may bias results. The linear visited sets use memory proportional to unique inodes and can make large trees slow. The traversal assumes a stable tree: concurrent renames or replacements can change results. No physical disk usage is inferred from logical sizes.
