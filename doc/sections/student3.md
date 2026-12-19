## File operations and file copying performance

*Büşranur Alaftargil (Student 3)*

### File names, permissions and open descriptors

`mylink` adds a hard link to the same inode, sharing data and permissions. `mysymlink` stores a pathname that `myreadlink` retrieves even for dangling links. If `readlink()` fills the buffer, the command enlarges it and retries before adding a null terminator. `myunlink` removes a name, leaving a symbolic link's target intact.

`mychmod` accepts octal modes `0000`–`07777`. `myumask` runs in a child, so masks `000`–`0777` leave the parent shell unchanged. For a file requested with mode `0666` in a private directory, `stat()` reported `0644` under `022` and `0600` under `077`. The child restores its mask and removes both resources even on output failure.

**Access after unlink.** In `tests/unlink_demo.c`, `stat()` failed with `ENOENT` after `unlink()` removed the only name. On the open descriptor, `fstat()` showed the same device and inode (69627) as the link count fell from 1 to 0. After `lseek()` reset the offset, `read()` recovered all 43 bytes and `memcmp()` confirmed equality. The program closed the descriptor and removed the directory. The filesystem can reclaim storage once the last reference disappears. We did not measure physical block release.

### Copy methods

`mycat_bench` uses `read()` and `write()` for single bytes (A) or blocks (B). C pairs `fgetc()` with `fputc()` and stores input as `int` to distinguish `0xFF` from `EOF`. D uses `fread()` and `fwrite()`. A and C ignore `BUFSIZE`.

Before truncation, the command compares device and inode numbers from `fstat()` to reject destinations that refer to the source, even through hard or symbolic links. It preserves null bytes, handles partial writes, frees buffers and reports I/O errors, including flush and close failures.

### E4 research question and hypotheses

> RQ4: What performance difference exists between system-call-based and standard-C-library-based copying methods?
>
> H1: Copying with the unbuffered system-call approach (one byte per read()/write()) takes longer than copying with the buffered system-call approach.
>
> H2: Increasing the buffer size used for read()/write() initially improves performance; however, the improvement is not expected to continue at the same rate under all conditions.

### Experimental design and validation

Both experiments used Ubuntu 22.04.3 LTS under WSL2, an Intel Core i7-11800H and ext4. The integrated shell built without warnings under GCC 11.4.0 and passed 84/84 Student 3 integration checks and 24/24 shell checks. A teammate separately reported 84/84 checks passing on Linux with GCC 13 and AddressSanitizer.

In the [original 20 MiB experiment](../results/e4_environment.csv) (`b55aabd`), B's total elapsed time over three runs was just 0.01 s below D's at both 8 and 64 KiB. Each gap equaled GNU time's 0.01 s display resolution, leaving both comparisons inconclusive. To reduce this limitation, the [supplemental 500 MiB experiment](../results/e4_large_environment.csv) used the same C implementation at `bee29b9` with a modified benchmark script (`tests/bench.sh --large`). A ran only at 20 MiB.

Within each workload, we varied the method and, for B and D, the buffer size. We kept the binary source and shell build fixed. Each configuration ran three consecutive times in Table 1 order. Each copy used a fresh destination and a new minishell process executing `mycat_bench METHOD BUFSIZE src dst`.

```bash
printf '%s\n' "$command" |
    /usr/bin/time -q -f '%e,%U,%S' -o timing "$minishell" >stdout 2>stderr || rc=$?
```

GNU time recorded elapsed (`%e`), user CPU (`%U`) and system CPU (`%S`) times in seconds, including shell startup and dispatch. Source generation and verification occurred outside the timed interval. File sizes and `cmp` confirmed **57/57 correct copies** ([30/30 at 20 MiB](../results/e4_raw.csv) and [27/27 at 500 MiB](../results/e4_large_raw.csv)). Each source's SHA-256 digest, inode and modification time remained unchanged.

### E4 results

**Table 1.** Arithmetic mean times in seconds for the [20 MiB](../results/e4_summary.csv) and [500 MiB](../results/e4_large_summary.csv) experiments, with three runs per configuration.

| Method | Bytes per request | 20 MiB (real / user / sys) | 500 MiB (real / user / sys) |
|:--------:|------------------:|---------------------------:|----------------------------:|
| A | 1 | 10.620 / 1.313 / 9.300 | — |
| B | 128 | 0.100 / 0.010 / 0.087 | 2.453 / 0.300 / 2.137 |
| B | 1,024 | 0.027 / 0.000 / 0.017 | 0.483 / 0.033 / 0.443 |
| B | 8,192 | 0.010 / 0.000 / 0.010 | 0.213 / 0.017 / 0.197 |
| B | 65,536 | 0.007 / 0.000 / 0.003 | 0.143 / 0.000 / 0.137 |
| C | 1 | 0.107 / 0.093 / 0.013 | 2.477 / 2.137 / 0.313 |
| D | 128 | 0.017 / 0.000 / 0.013 | 0.417 / 0.170 / 0.240 |
| D | 1,024 | 0.013 / 0.000 / 0.010 | 0.300 / 0.047 / 0.250 |
| D | 8,192 | 0.013 / 0.000 / 0.003 | 0.253 / 0.017 / 0.233 |
| D | 65,536 | 0.010 / 0.000 / 0.007 | 0.167 / 0.000 / 0.163 |

Averaging accounts for the third decimal. At 64 KiB, B's [20 MiB readings](../results/e4_results.csv) of 0.01, 0.01 and 0.00 s averaged approximately 0.007 s. Zero can indicate time below the reporting resolution.

![Mean elapsed seconds for B and D by buffer size, with separate plots for the 20 MiB and 500 MiB sources](../results/e4_chart.png)

*Figure 1. Mean elapsed time for B and D with (a) 20 MiB and (b) 500 MiB sources. Both axes use logarithmic scales. The panels have separate time ranges in seconds.*

### Interpretation and limitations

**H1 is supported at 20 MiB.** A averaged 10.620 s compared with 0.100 s for the slowest B configuration. A issued two system calls per byte and averaged 9.300 s of system CPU time. B spreads the cost of kernel transitions across a block.

**H2.** At 20 MiB, successive eightfold increases in B's buffer size reduced mean elapsed time by approximately 0.073, 0.017 and 0.003 s. The final gain was below one timer step. At 500 MiB, the same steps reduced B's mean time by approximately **80.3%, 55.9% and 32.8%**, each relative to the preceding unrounded mean. These diminishing gains support H2 under the tested conditions.

**RQ4.** The faster interface depended on request size. At 20 MiB, A took about 100 times as long as C (0.107 s). Stream buffering reduces system calls, but C still calls two library functions per byte. At 500 MiB, C averaged 2.137 s of user CPU time and 0.313 s of system CPU time.

D recorded lower mean elapsed times than B at 128 and 1,024 bytes in both experiments, consistent with library buffering. At 500 MiB, B's mean was lower by approximately 0.040 s at 8 KiB and 0.023 s at 64 KiB (Figure 1b). The latter gap spans only about two timer steps.

**Limitations.** We left caches intact, so generation and verification may have favored later runs in the fixed order. Three repetitions on one WSL2 host do not establish statistical significance or a universal advantage. Without `fsync()`, the timings cannot establish when data reached persistent storage.
