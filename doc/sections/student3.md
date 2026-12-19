## File operations and file copying performance

*Büşranur Alaftargil (Student 3)*

### File names and permissions

In `src/file_ops.c`, `mylink` creates a hard link with `link()`. Both names refer to the same inode and share the file's contents and permissions. Removing either name leaves the other usable. `mysymlink` stores a pathname with `symlink()`. Even for a dangling link, `myreadlink` retrieves that pathname with `readlink()`. It doubles the buffer and retries if the buffer fills, then adds the terminating null byte. `myunlink` removes a directory entry with `unlink()`, leaving a symbolic link's target intact.

`mychmod` validates octal modes from `0000` to `07777` before calling `chmod()`. The shell design assigns `myumask` to a child process to preserve the parent's mask. The command applies a mask from `000` to `0777` with `umask()` and requests mode `0666` for a temporary file in a private directory. Mask `022`, for example, yields `0644`. The command restores the original mask, reports permissions using `stat()` and removes both temporary resources.

### Access through an open file descriptor

In `tests/unlink_demo.c`, the program wrote 43 bytes to a new file and called `unlink()` while keeping its descriptor open. Table 1 records one run.

**Table 1. File identity and pathname access during the unlink demonstration.**

| Observation | Before `unlink()` | After `unlink()` |
|---|---|---|
| Pathname | Created by `open()` | `stat()` failed with `ENOENT` |
| Inode number from `fstat()` | 69376 | 69376 |
| Hard link count | 1 | 0 |

The unchanged device and inode numbers identified the same file. The link count tracked directory entries, while the descriptor retained an independent reference. After `lseek()` reset the offset, `read()` recovered all 43 bytes and `memcmp()` confirmed an exact match. The program closed the descriptor and removed the directory. Storage becomes eligible for reclamation when the last reference disappears. The demonstration did not measure physical block reclamation.

### File copying methods

Table 2 lists the four `mycat_bench` methods. A and B use system calls, while C and D use the standard C library. A and C ignore the buffer size argument. Both request one byte at a time, although the library can buffer data internally in Method C.

**Table 2. Copy methods and planned E4 configurations.**

| Method | I/O functions | Bytes per request | Configurations |
|:---:|---|---|---:|
| A | `read`, `write` | 1 | 1 |
| B | `read`, `write` | 128, 1024, 8192, 65536 | 4 |
| C | `fgetc`, `fputc` | 1 | 1 |
| D | `fread`, `fwrite` | 128, 1024, 8192, 65536 | 4 |

Before truncation, `mycat_bench` compares device and inode numbers using `fstat()` on both descriptors. It rejects destinations that refer to the source, including hard and symbolic links.

All methods preserve null bytes. Method C stores `fgetc()` results in an `int` to distinguish `0xFF` from `EOF`. B and D complete partial writes and copy only the bytes read. A and B retry interrupted system calls. Cleanup flushes output streams, closes files and frees buffers. I/O errors, including flush and close failures, produce a nonzero status.

### E4 research question and hypotheses

> RQ4: What performance difference exists between system-call-based and standard-C-library-based copying methods?
>
> H1: Copying with the unbuffered system-call approach (one byte per read()/write()) takes longer than copying with the buffered system-call approach.
>
> H2: Increasing the buffer size used for read()/write() initially improves performance; however, the improvement is not expected to continue at the same rate under all conditions.

**Theoretical expectations.** Assuming full transfers and excluding the final end-of-file check, a 20 MiB copy would require 20,971,520 `read()` and `write()` pairs in A and 2,560 in B at 8192 bytes. Fewer system calls could reduce elapsed time (H1). As data transfer costs dominate, larger buffers may yield diminishing gains (H2).

### E4 experimental design

- The **independent variables** are the copy method (A–D) and, for B and D only, the buffer size listed in Table 2.
- The **dependent variables** are elapsed time (`real`), user CPU time (`user`) and kernel CPU time (`system`). GNU `/usr/bin/time` will measure each in seconds, including shell startup and dispatch.
- The **controlled variables** include the host, minishell build, filesystem and input. All runs will use one 20 MiB binary source generated from `/dev/urandom` and a fresh destination in the same directory.

After verifying a small binary copy through the integrated shell, `tests/bench.sh` will run the ten configurations in Table 2 in order. Three consecutive repetitions per configuration give 30 planned timed executions.

Source generation, verification and aggregation fall outside the timed interval. After each run, the script checks the exit status, compares file sizes, verifies byte equality with `cmp` and checks the source against its original SHA-256 digest and metadata. It retains slow and failed runs. Only successful runs contribute to each configuration's arithmetic means.

The script records the environment and run order. It leaves filesystem caches intact, so generation and verification may warm the cache and favor later runs. Three repetitions limit estimates of variability. Without `fsync()`, completion does not establish that data reached persistent storage.

### Functional validation

Earlier testing reported 331/331 successful standalone checks and 109/109 successful copy correctness checks. At revision `36665bd`, the 83 planned checks in `tests/test_fileops.sh` yielded **1 PASS, 1 FAIL, 81 BLOCKED**. The unlink demonstration passed. The dispatch check failed because that shell printed arguments without executing `myreadlink`, leaving 81 checks unexecuted. Revision `43ac047` adds command dispatch. Testing that shell with the Student 3 implementation remains pending.

### E4 results and discussion

**Pending integrated shell testing and E4 measurements.** The performance chart, answer to RQ4 and evaluation of both hypotheses await verified benchmark data.

For RQ4, the analysis will compare all three mean times for A and C at one byte per request and for B and D at each matching buffer size. For H1, it will compare mean elapsed time for A with that for each B configuration. For H2, it will examine changes in mean elapsed time with each eightfold increase in B's buffer size. Conclusions will be limited to the tested conditions.
