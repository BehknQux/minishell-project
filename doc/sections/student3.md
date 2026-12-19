## File operations and file copying performance

*Büşranur Alaftargil (Student 3)*

### File names, permissions and open descriptors

`mylink` creates a hard link to the same inode, so both names share contents and permissions. `mysymlink` stores a pathname that `myreadlink` can retrieve even for a dangling link. If `readlink()` fills its buffer, the command retries with a larger buffer before adding the null terminator. `myunlink` removes a directory entry. Removing a symbolic link leaves its target intact.

`mychmod` accepts octal modes from `0000` to `07777`. The shell runs `myumask` in a child process so the parent's mask remains unchanged. The child applies a mask from `000` to `0777` and requests mode `0666` for a temporary file in a private directory. Masks `022` and `077` yielded `0644` and `0600`, respectively. The child restores its mask, reports the mode from `stat()` and removes both temporary resources even if output fails.

**Access after unlink.** In `tests/unlink_demo.c`, `unlink()` removed the file's only name. A subsequent `stat()` failed with `ENOENT`. On the open descriptor, `fstat()` showed the same device and inode (69627 in this run) as the link count fell from 1 to 0. After `lseek()` reset the offset, `read()` recovered all 43 bytes and `memcmp()` confirmed an exact match. The program closed the descriptor and removed the directory. The filesystem can reclaim storage after the last reference disappears. Physical block reclamation was not measured.

### Copy methods

`mycat_bench` uses `read()` and `write()` in A and B. Method C uses `fgetc()` and `fputc()`, storing input in an `int` to distinguish `0xFF` from `EOF`. Method D uses `fread()` and `fwrite()`. A and C request one byte per call and ignore the buffer size argument. B and D transfer blocks.

Before truncation, the command compares device and inode numbers from `fstat()` on both descriptors. It rejects any destination that refers to the source, including hard and symbolic links. All methods preserve null bytes and report I/O errors. Block transfers handle partial writes. Cleanup checks flush and close operations and frees buffers.

### E4 research question and hypotheses

> RQ4: What performance difference exists between system-call-based and standard-C-library-based copying methods?
>
> H1: Copying with the unbuffered system-call approach (one byte per read()/write()) takes longer than copying with the buffered system-call approach.
>
> H2: Increasing the buffer size used for read()/write() initially improves performance; however, the improvement is not expected to continue at the same rate under all conditions.

### Experimental design and validation

We tested commit `b55aabd` on [Ubuntu 22.04.3 LTS under WSL2](../results/e4_environment.csv) with an Intel Core i7-11800H and an ext4 filesystem. GCC 11.4.0 compiled the integrated shell with zero warnings. It passed 84/84 Student 3 integration checks and 24/24 shell checks. A teammate independently reported 84/84 checks passing on Linux with GCC 13 and AddressSanitizer.

The independent variables were the copy method and, for B and D, the buffer size. All 30 runs used the same 20 MiB binary source and shell build. We ran each of the ten configurations three consecutive times in Table 1 order, with a fresh destination each time.

GNU `/usr/bin/time` measured elapsed (real), user CPU and system CPU time, including shell startup and dispatch. Source generation and verification occurred outside the timed interval. File size checks and bytewise comparison with `cmp` confirmed 30/30 correct copies. The source's SHA-256 digest, inode and modification time remained unchanged.

### E4 results

**Table 1. [Arithmetic mean times](../results/e4_summary.csv) in seconds for three runs per configuration.**

| Method | Bytes per request | Real (s) | User (s) | System (s) |
|:---:|---:|---:|---:|---:|
| A | 1 | 10.620 | 1.313 | 9.300 |
| B | 128 | 0.100 | 0.010 | 0.087 |
| B | 1,024 | 0.027 | 0.000 | 0.017 |
| B | 8,192 | 0.010 | 0.000 | 0.010 |
| B | 65,536 | 0.007 | 0.000 | 0.003 |
| C | 1 | 0.107 | 0.093 | 0.013 |
| D | 128 | 0.017 | 0.000 | 0.013 |
| D | 1,024 | 0.013 | 0.000 | 0.010 |
| D | 8,192 | 0.013 | 0.000 | 0.003 |
| D | 65,536 | 0.010 | 0.000 | 0.007 |

The [raw GNU time readings](../results/e4_raw.csv) had a resolution of 0.01 s. The third decimal reflects averaging. For B at 65,536 bytes, the [three readings](../results/e4_results.csv) of 0.01, 0.01 and 0.00 s averaged approximately 0.007 s. A displayed zero can represent time below the reporting resolution.

![Mean real time in seconds for methods B and D at four buffer sizes](../results/e4_chart.png)

*Figure 1. Mean elapsed time for buffered system calls (B) and standard C block I/O (D). Each horizontal step increases the buffer size eightfold.*

### Interpretation and limitations

**H1 is supported.** Mean elapsed time was 10.62 s for A and 0.100 s for the slowest B configuration. A issues one read and one write per byte, incurring repeated kernel transitions. Its mean system CPU time was 9.30 s. B spreads that overhead across a block of bytes.

**H2 is consistent with the observed pattern.** Successive eightfold increases in B's buffer size reduced mean elapsed time by approximately 0.073, 0.017 and 0.003 s. The final gain was smaller than one timer step.

**RQ4.** The standard C library's advantage depended on request size. For one-byte requests, A took about 100 times as long as C, which averaged 0.107 s. Standard C streams can serve many character operations from internal buffers, reducing system calls. D had lower mean times than B at 128 and 1,024 bytes. At both 8,192 and 65,536 bytes, B's three runs totaled just 0.01 s less than D's. This difference of one timer step across three runs leaves both comparisons inconclusive.

We did not clear filesystem caches. Source generation and verification may have favored later runs in the fixed order. Three repetitions on one WSL2 host limit generalization. We make no claim of statistical significance. Without `fsync()`, the timings do not establish when data reached persistent storage.
