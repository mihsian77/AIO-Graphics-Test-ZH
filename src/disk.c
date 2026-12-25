// AIO Graphics Test - disk (drive) read/write speed test.
//
// Writes a temp file sequentially (write-through, then FlushFileBuffers so the
// data really lands on the device), reads it back (sequential + random 4 KB),
// then does a burst of random 4 KB writes. Reports MB/s (decimal, 1e6 bytes) and
// IOPS, the units drive benchmarks conventionally use.
//
// The catch on Wine/Winlator: FILE_FLAG_NO_BUFFERING is usually ignored, so a
// read right after the write is served from the Linux page cache (RAM) and looks
// absurdly fast. In real-flash mode we defeat that by writing a second file the
// size of the device's RAM after the write - that evicts the test file's pages
// from the cache (LRU), so the read passes hit the storage cold.
//
// Real-flash mode busts the cache TWICE - once before each read - because both
// reads warm the file and would poison the other:
//   write -> buster #1 -> sequential read (cold) -> buster #2 -> random read
//   (cold) -> random write
// The sequential read pulls the whole file into cache, so without buster #2 the
// random read just hits RAM (~500k IOPS / 2 GB/s - the original bug). Note the
// random read alone can't precede the sequential one either: even with a RANDOM
// hint, the kernel's async readahead loads neighbour pages the random reads never
// reuse (so the random average stays honestly cold) yet leaves the file fully
// resident for a following sequential pass. Two flushes is the only reliable fix
// on Wine, where FILE_FLAG_NO_BUFFERING is ignored.
//
// Method matches CrossPlatformDiskTest (CPDT, com.Saplin.CPDT) so the numbers are
// comparable to that on-device benchmark:
//   - Random read/write visit a SHUFFLED set of UNIQUE 4 KiB block offsets (each
//     block touched at most once, so a repeat can't be served from RAM), and run
//     for a fixed 7-second window rather than a fixed op count.
//   - The random WRITE is flushed PER OP (FlushFileBuffers). On the Android device
//     CPDT runs with write-buffering off, which makes it fsync() every write; under
//     Wine FlushFileBuffers is the analog. Without it, Wine ignores WRITE_THROUGH,
//     lets the scattered writes coalesce in the page cache, and the figure balloons
//     to RAM speed (measured 1.7 GB/s vs CPDT's 40 MB/s). The per-op flush gives the
//     committed-write speed CPDT reports. It runs last so it doesn't dirty the file
//     before the reads.
//
// Copyright (c) 2026 The412Banner. Licensed under Apache-2.0 (see LICENSE).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disk.h"

// Set as `err` when the UI asked to stop: the temp files are still deleted below,
// so a cancelled run never leaves multi-GB files behind.
#define DISK_CANCELLED "已取消：临时文件已清理。"

#define DISK_BLOCK    (4u * 1024u * 1024u)  // sequential block: 4 MiB (CPDT bigBlock)
#define DISK_RAND_SZ  4096u                  // random read/write size: 4 KiB (CPDT smallBlock)
#define DISK_RAND_SECS 7.0                    // CPDT runs each random test for a fixed 7 s window
#define DISK_RAND_CAP (1u << 20)              // cap on shuffled unique positions (CPDT maxBlocksInTest)
#define DISK_REPORT_CAP 4096                  // report buffer (room for a long path + notes)

static double now_sec(LARGE_INTEGER freq) {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)freq.QuadPart;
}

// Page-aligned buffer (needed for FILE_FLAG_NO_BUFFERING). VirtualAlloc returns
// page-aligned memory, which satisfies any volume sector alignment in practice.
static void *aligned_alloc_pages(size_t n) {
    return VirtualAlloc(NULL, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}
static void aligned_free_pages(void *p) {
    if (p) VirtualFree(p, 0, MEM_RELEASE);
}

// Build a Fisher-Yates-shuffled array of unique 4 KiB block offsets covering the
// file (capped at DISK_RAND_CAP blocks, like CPDT). Visiting each block at most
// once is what keeps random reads honest - a repeated offset could be served from
// the page cache. Caller frees with free(). Sets *out_n; returns NULL on OOM.
static uint64_t *make_shuffled_offsets(uint64_t slots, uint64_t *out_n) {
    uint64_t n = slots < DISK_RAND_CAP ? slots : DISK_RAND_CAP;
    if (n == 0) { *out_n = 0; return NULL; }
    uint64_t *a = (uint64_t *)malloc((size_t)n * sizeof(uint64_t));
    if (!a) { *out_n = 0; return NULL; }
    for (uint64_t i = 0; i < n; i++) a[i] = i * (uint64_t)DISK_RAND_SZ;
    uint32_t s = 0x2545f491u;
    for (uint64_t i = n - 1; i > 0; i--) {
        s = s * 1664525u + 1013904223u;
        uint64_t j = (uint64_t)(s % (uint32_t)(i + 1));
        uint64_t t = a[i]; a[i] = a[j]; a[j] = t;
    }
    *out_n = n;
    return a;
}

// Write `bytes` of `buf` (DISK_BLOCK each) to `path`, write-through + flushed so
// it really hits the device. Used for both the (timed) test file and the
// (untimed) cache-buster. Returns 1 on success, 0 on failure.
static void disk_prog(AioDiskProgress *prog, int phase, double frac, double cur_mbps,
                      long base, long span);

static int write_file_blocks(const char *path, uint64_t bytes, const void *buf,
                             AioDiskProgress *prog, long base, long span) {
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    uint64_t done = 0;
    for (uint64_t off = 0; off < bytes; off += DISK_BLOCK) {
        if (prog && prog->cancel) { ok = 0; break; }
        DWORD wrote = 0;
        if (!WriteFile(h, buf, DISK_BLOCK, &wrote, NULL) || wrote != DISK_BLOCK) { ok = 0; break; }
        done += DISK_BLOCK;
        if (prog && bytes > 0 && (off & (DISK_BLOCK * 15)) == 0)
            disk_prog(prog, AIO_DISK_PHASE_BUSTER, (double)done / (double)bytes, 0.0, base, span);
    }
    if (!prog || !prog->cancel) FlushFileBuffers(h);  // a cancelled file is deleted next
    CloseHandle(h);
    return ok;
}

// Map a sequential MB/s figure to a consumer storage class. Thresholds are set a
// little below the raw-spec headline numbers because we measure in-container (Wine
// + the container FS add overhead), so this is a floor - the real chip is often a
// tier higher, hence the "or better" hedge in the report.
static const char *disk_class_for(double seq_mbps) {
    if (seq_mbps < 120) return "SD card / slow eMMC";
    if (seq_mbps < 280) return "eMMC 5.x";
    if (seq_mbps < 600) return "UFS 2.0-2.1";
    if (seq_mbps < 1300) return "UFS 2.2 / UFS 3.0";
    if (seq_mbps < 2600) return "UFS 3.1";
    if (seq_mbps < 4200) return "UFS 4.0";
    return "UFS 4.0+ / NVMe SSD";
}

// Publish a live progress snapshot (no-op if prog is NULL). base/span are the
// overall-progress window (0..1000) this phase occupies; frac is 0..1 within it.
static void disk_prog(AioDiskProgress *prog, int phase, double frac, double cur_mbps,
                      long base, long span) {
    if (!prog) return;
    if (frac < 0.0) frac = 0.0; else if (frac > 1.0) frac = 1.0;
    prog->phase = phase;
    prog->phase_x1000 = (long)(frac * 1000.0);
    prog->overall_x1000 = base + (long)(frac * (double)span);
    prog->cur_mbps = cur_mbps;
}

char *aio_disk_run_ex(int size_mb, int defeat_cache, aio_disk_progress_fn progress, void *user,
                      AioDiskResult *out) {
    return aio_disk_run_ex2(size_mb, defeat_cache, progress, user, out, NULL);
}

char *aio_disk_run_ex2(int size_mb, int defeat_cache, aio_disk_progress_fn progress, void *user,
                       AioDiskResult *out, AioDiskProgress *prog) {
    if (out) { memset(out, 0, sizeof(*out)); }
    if (prog) {
        memset((void *)prog, 0, sizeof(*prog));
        prog->phase = AIO_DISK_PHASE_SEQ_WRITE;
    }
    char *report = (char *)malloc(DISK_REPORT_CAP);
    if (!report) return NULL;
    report[0] = '\0';

    if (size_mb < 4) size_mb = 4;
    // Round the file size up to a whole number of 4 MiB blocks so unbuffered
    // reads always land on full, sector-aligned blocks.
    uint64_t total = (uint64_t)size_mb * 1024u * 1024u;
    if (total % DISK_BLOCK) total += DISK_BLOCK - (total % DISK_BLOCK);
    uint64_t nblocks = total / DISK_BLOCK;
    unsigned file_mib = (unsigned)(total / (1024u * 1024u));

    // Temp file paths: %TEMP%\AIO-Graphics-Test_disk{,_buster}.tmp.
    char dir[MAX_PATH], path[MAX_PATH], buster[MAX_PATH];
    DWORD dn = GetTempPathA(sizeof(dir), dir);
    if (dn == 0 || dn >= sizeof(dir)) strcpy(dir, ".\\");
    snprintf(path, sizeof(path), "%sAIO-Graphics-Test_disk.tmp", dir);
    snprintf(buster, sizeof(buster), "%sAIO-Graphics-Test_buster.tmp", dir);

    // Physical RAM + free space - used to size the cache-buster in real-flash mode.
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    uint64_t ram = GlobalMemoryStatusEx(&ms) ? (uint64_t)ms.ullTotalPhys : 0;
    ULARGE_INTEGER freeb;
    freeb.QuadPart = 0;
    GetDiskFreeSpaceExA(dir, &freeb, NULL, NULL);

    // Cache-buster size: ~1.1x RAM so the test file is fully evicted, rounded to a
    // block. Capped so test + buster + a 512 MiB margin still fit in free space.
    uint64_t buster_bytes = 0;
    int buster_short = 0;  // had to shrink the buster (read may be partly cached)
    int buster_capped = 0; // shrank because of the size cap, not because space ran out
    if (defeat_cache && ram > 0) {
        buster_bytes = ram + ram / 10;
        buster_bytes -= buster_bytes % DISK_BLOCK;
        // Cap at 2 GiB: on phones with 12-16 GB RAM a RAM-sized buster would fill
        // the Winlator container's C: drive. 2 GiB is enough to evict most phone
        // page caches without risking disk-full on a fixed-size container image.
        const uint64_t BUSTER_CAP = 2ull * 1024 * 1024 * 1024;
        if (buster_bytes > BUSTER_CAP) { buster_bytes = BUSTER_CAP; buster_short = 1; buster_capped = 1; }
        uint64_t margin = 512ull * 1024 * 1024;
        if (freeb.QuadPart > 0 && total + buster_bytes + margin > freeb.QuadPart) {
            uint64_t avail = (freeb.QuadPart > total + margin) ? freeb.QuadPart - total - margin : 0;
            avail -= avail % DISK_BLOCK;
            if (avail < buster_bytes) { buster_bytes = avail; buster_short = 1; }
        }
    }

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);

    void *buf = aligned_alloc_pages(DISK_BLOCK);
    if (!buf) {
        snprintf(report, DISK_REPORT_CAP,
                 "磁盘读写速度\r\n\r\n无法分配 I/O 缓冲区。");
        if (out) snprintf(out->err, sizeof(out->err), "无法分配 I/O 缓冲区。");
        return report;
    }
    // Fill with non-trivial data so compression / sparse-file optimisations can't
    // cheat the write figure (a simple LCG over the whole block).
    {
        uint32_t *w = (uint32_t *)buf;
        uint32_t s = 0x1234567u;
        for (size_t i = 0; i < DISK_BLOCK / sizeof(uint32_t); i++) {
            s = s * 1664525u + 1013904223u;
            w[i] = s;
        }
    }

    double write_mbps = 0.0, read_mbps = 0.0, rand_mbps = 0.0, rand_iops = 0.0;
    double randw_mbps = 0.0, randw_iops = 0.0;
    double t_write = 0.0, t_read = 0.0, t_rand = 0.0, t_randw = 0.0;
    uint64_t rand_ops = 0, randw_ops = 0;  // 4 KiB ops completed in the 7 s window
    const char *err = NULL;

    // ---- Sequential write (write-through, timed) ---------------------------
    {
        HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            err = "无法创建临时文件（存储空间不足或只读？）。";
        } else {
            double t0 = now_sec(freq);
            for (uint64_t b = 0; b < nblocks && !err; b++) {
                if (prog && prog->cancel) { err = DISK_CANCELLED; break; }
                DWORD wrote = 0;
                if (!WriteFile(h, buf, DISK_BLOCK, &wrote, NULL) || wrote != DISK_BLOCK)
                    err = "写入中途失败（存储空间不足？）。";
                if ((b & 7) == 0) {
                    double el = now_sec(freq) - t0;
                    double mbps = el > 0.0 ? (double)((b + 1) * DISK_BLOCK) / 1e6 / el : 0.0;
                    disk_prog(prog, AIO_DISK_PHASE_SEQ_WRITE, (double)(b + 1) / (double)nblocks,
                              mbps, 0, 200);
                }
            }
            if (!err) FlushFileBuffers(h);  // make sure it actually hit the device
            double t1 = now_sec(freq);
            CloseHandle(h);
            if (!err) {
                t_write = t1 - t0;
                if (t_write > 0.0) write_mbps = (double)total / 1e6 / t_write;
            }
        }
    }
    if (prog) { prog->seq_write_mbps = write_mbps; disk_prog(prog, AIO_DISK_PHASE_SEQ_WRITE, 1.0, write_mbps, 0, 200); }

    // Live update after the write phase.
    if (progress && !err) {
        snprintf(report, DISK_REPORT_CAP,
                 "磁盘读写速度\r\n"
                 "=======================\r\n\r\n"
                 "测试文件 : %s\r\n"
                 "文件大小 : %u MiB（块大小 4 MiB）\r\n\r\n"
                 "顺序写入 : %7.1f MB/s   （%.2f 秒）\r\n"
                 "顺序读取 : %s\r\n",
                 path, file_mib, write_mbps, t_write,
                 (defeat_cache && buster_bytes > 0) ? "正在清空缓存，随后冷读..."
                                                    : "读取中...");
        progress(user, report);
    }

    // ---- Cache-buster: evict the test file from the page cache --------------
    // Real-flash mode only. Writing a file ~= RAM pushes the just-written test
    // file out of the cache (LRU on clean pages), so the read below hits flash.
    if (!err && defeat_cache && buster_bytes > 0) {
        disk_prog(prog, AIO_DISK_PHASE_BUSTER, 0.0, 0.0, 200, 80);
        if (!write_file_blocks(buster, buster_bytes, buf, prog, 200, 80)) {
            // Cancelled mid-buster: abort the run instead of falling back.
            if (prog && prog->cancel) err = DISK_CANCELLED;
            // Non-fatal: if the buster can't be written, fall back to a (cached)
            // read rather than failing the whole run.
            buster_short = 1;
            buster_bytes = 0;
        }
    }

    // ---- Sequential read (cold off buster #1 in real-flash mode) -----------
    if (!err) {
        HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_FLAG_NO_BUFFERING | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (h == INVALID_HANDLE_VALUE)  // Wine/Winlator may reject NO_BUFFERING
            h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                            FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            err = "无法重新打开临时文件进行读取。";
        } else {
            double t0 = now_sec(freq);
            for (uint64_t b = 0; b < nblocks && !err; b++) {
                if (prog && prog->cancel) { err = DISK_CANCELLED; break; }
                DWORD got = 0;
                if (!ReadFile(h, buf, DISK_BLOCK, &got, NULL) || got != DISK_BLOCK)
                    err = "读取中途失败。";
                if ((b & 7) == 0) {
                    double el = now_sec(freq) - t0;
                    double mbps = el > 0.0 ? (double)((b + 1) * DISK_BLOCK) / 1e6 / el : 0.0;
                    disk_prog(prog, AIO_DISK_PHASE_SEQ_READ, (double)(b + 1) / (double)nblocks,
                              mbps, 280, 170);
                }
            }
            double t1 = now_sec(freq);
            CloseHandle(h);
            if (!err) {
                t_read = t1 - t0;
                if (t_read > 0.0) read_mbps = (double)total / 1e6 / t_read;
            }
        }
    }

    // ---- Cache-buster #2: re-evict before the random read ------------------
    // The sequential read above re-warmed the whole file (its readahead leaves
    // neighbour pages resident even past what it returned), so without flushing
    // again the random read would be served from RAM. Rewrite the buster file -
    // RAM-worth of fresh write-through pushes the test file back out via LRU.
    if (prog) { prog->seq_read_mbps = read_mbps; disk_prog(prog, AIO_DISK_PHASE_SEQ_READ, 1.0, read_mbps, 280, 170); }
    if (!err && defeat_cache && buster_bytes > 0) {
        disk_prog(prog, AIO_DISK_PHASE_BUSTER, 0.0, 0.0, 450, 70);
        if (!write_file_blocks(buster, buster_bytes, buf, prog, 450, 70)) {
            if (prog && prog->cancel) err = DISK_CANCELLED;
            else buster_short = 1;  // second flush failed: random read may read cached
        }
    }

    // ---- Random 4 KB read (cold off buster #2 in real-flash mode) ----------
    if (!err) {
        HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_FLAG_NO_BUFFERING | FILE_FLAG_RANDOM_ACCESS, NULL);
        if (h == INVALID_HANDLE_VALUE)
            h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                            FILE_FLAG_RANDOM_ACCESS, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            uint64_t plan_n = 0;
            uint64_t *plan = make_shuffled_offsets(total / DISK_RAND_SZ, &plan_n);
            if (!plan) {
                err = "内存不足，无法生成随机访问方案。";
            } else {
                double t0 = now_sec(freq);
                for (uint64_t i = 0; i < plan_n && !err; i++) {
                    if (prog && prog->cancel) { err = DISK_CANCELLED; break; }
                    LARGE_INTEGER li;
                    li.QuadPart = (LONGLONG)plan[i];
                    if (!SetFilePointerEx(h, li, NULL, FILE_BEGIN)) { err = "定位失败。"; break; }
                    DWORD got = 0;
                    if (!ReadFile(h, buf, DISK_RAND_SZ, &got, NULL) || got != DISK_RAND_SZ) {
                        err = "随机读取失败。"; break;
                    }
                    rand_ops++;
                    // CPDT-style fixed window: stop after 7 s (check every 256 ops).
                    if ((i & 255) == 0) {
                        double el = now_sec(freq) - t0;
                        double mbps = el > 0.0 ? (double)rand_ops * DISK_RAND_SZ / 1e6 / el : 0.0;
                        disk_prog(prog, AIO_DISK_PHASE_RAND_READ, el / DISK_RAND_SECS, mbps, 520, 240);
                        if (el >= DISK_RAND_SECS) break;
                    }
                }
                double t1 = now_sec(freq);
                free(plan);
                if (!err) {
                    t_rand = t1 - t0;
                    if (t_rand > 0.0 && rand_ops > 0) {
                        rand_iops = (double)rand_ops / t_rand;
                        rand_mbps = (double)rand_ops * DISK_RAND_SZ / 1e6 / t_rand;
                    }
                }
                if (prog) {
                    prog->rand_read_mbps = rand_mbps;
                    prog->rand_read_iops = rand_iops;
                    disk_prog(prog, AIO_DISK_PHASE_RAND_READ, 1.0, rand_mbps, 520, 240);
                }
            }
            CloseHandle(h);
        }
    }

    // ---- Random 4 KB write (LAST; WRITE_THROUGH + per-op flush; 7 s window) ----
    // Each scattered 4 KiB write is committed to the device before the next
    // (WRITE_THROUGH handle + a FlushFileBuffers per op). That's the Wine analog of
    // CPDT's per-op fsync on Android (write-buffering off) and gives the same
    // committed-write speed (~tens of MB/s). Without the per-op flush, Wine ignores
    // WRITE_THROUGH and the writes coalesce in cache, reporting RAM speed. Writes hit
    // a shuffled set of unique offsets for up to 7 s. Runs after the reads so it
    // doesn't dirty the file beforehand.
    if (!err) {
        HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            uint64_t plan_n = 0;
            uint64_t *plan = make_shuffled_offsets(total / DISK_RAND_SZ, &plan_n);
            if (!plan) {
                err = "内存不足，无法生成随机访问方案。";
            } else {
                double t0 = now_sec(freq);
                for (uint64_t i = 0; i < plan_n && !err; i++) {
                    if (prog && prog->cancel) { err = DISK_CANCELLED; break; }
                    LARGE_INTEGER li;
                    li.QuadPart = (LONGLONG)plan[i];
                    if (!SetFilePointerEx(h, li, NULL, FILE_BEGIN)) { err = "定位失败。"; break; }
                    DWORD wrote = 0;
                    if (!WriteFile(h, buf, DISK_RAND_SZ, &wrote, NULL) || wrote != DISK_RAND_SZ) {
                        err = "随机写入失败。"; break;
                    }
                    FlushFileBuffers(h);  // commit THIS write before timing the next
                    randw_ops++;
                    if ((randw_ops & 31) == 0) {
                        double el = now_sec(freq) - t0;
                        double mbps = el > 0.0 ? (double)randw_ops * DISK_RAND_SZ / 1e6 / el : 0.0;
                        disk_prog(prog, AIO_DISK_PHASE_RAND_WRITE, el / DISK_RAND_SECS, mbps, 760, 240);
                        if (el >= DISK_RAND_SECS) break;
                    }
                }
                double t1 = now_sec(freq);
                free(plan);
                if (!err) {
                    t_randw = t1 - t0;
                    if (t_randw > 0.0 && randw_ops > 0) {
                        randw_iops = (double)randw_ops / t_randw;
                        randw_mbps = (double)randw_ops * DISK_RAND_SZ / 1e6 / t_randw;
                    }
                }
                if (prog) {
                    prog->rand_write_mbps = randw_mbps;
                    prog->rand_write_iops = randw_iops;
                    disk_prog(prog, AIO_DISK_PHASE_RAND_WRITE, 1.0, randw_mbps, 760, 240);
                }
            }
            CloseHandle(h);
        }
    }

    DeleteFileA(path);    // clean up the temp files
    DeleteFileA(buster);
    aligned_free_pages(buf);

    if (err) {
        snprintf(report, DISK_REPORT_CAP,
                 "磁盘读写速度\r\n"
                 "=======================\r\n\r\n"
                 "测试文件 : %s\r\n\r\n"
                 "错误：%s\r\n",
                 path, err);
        if (out) snprintf(out->err, sizeof(out->err), "%s", err);
        return report;
    }

    // Build the per-mode footnote about read accuracy.
    char note[1536];
    double ram_gb = (double)ram / (1024.0 * 1024.0 * 1024.0);
    if (defeat_cache) {
        if (buster_bytes > 0 && !buster_short)
            snprintf(note, sizeof(note),
                     "模式：真实闪存。两次读取都是冷读——每次读取前写入一个 %llu MiB 的\r\n"
                     "清缓存文件（设备内存约 %.1f GB），把测试文件挤出系统页缓存，\r\n"
                     "让顺序和随机读取都反映存储速度而不是内存速度。\r\n"
                     "随机写入每次写完立即落盘（真实提交速度）。",
                     (unsigned long long)(buster_bytes / (1024 * 1024)), ram_gb);
        else if (buster_capped)
            snprintf(note, sizeof(note),
                     "模式：真实闪存（部分生效）。为避免写满容器 C 盘，清缓存文件\r\n"
                     "上限固定为 2048 MiB（设备内存约 %.1f GB）。内存这么大时读取\r\n"
                     "仍可能有一部分来自缓存，请把读取数字当作下限。写入数字始终真实。",
                     ram_gb);
        else
            snprintf(note, sizeof(note),
                     "模式：真实闪存（部分生效）。剩余空间不足以写入与内存等大的\r\n"
                     "清缓存文件（设备内存约 %.1f GB），读取可能仍部分命中缓存而偏高。\r\n"
                     "腾出一些存储空间即可改善。",
                     ram_gb);
    } else {
        snprintf(note, sizeof(note),
                 "模式：快速。读取阶段的数据来自系统页缓存（文件刚写完），\r\n"
                 "顺序和随机读取都是内存速度，不是真实闪存速度。需要真实读取\r\n"
                 "数字请用“真实闪存读取”按钮。（两种模式的写入都使用直写并落盘，\r\n"
                 "始终真实。）");
    }

    // Storage-class estimate: from sequential write (always real) and, in
    // real-flash mode, the cold read (use whichever is higher - tiers are usually
    // quoted by peak sequential). The cached quick-mode read and random are NOT
    // used (they'd mis-rate the class).
    double seq_signal = write_mbps;
    if (defeat_cache && read_mbps > seq_signal) seq_signal = read_mbps;
    const char *cls = disk_class_for(seq_signal);

    snprintf(report, DISK_REPORT_CAP,
             "磁盘读写速度\r\n"
             "=======================\r\n\r\n"
             "测试文件 : %s\r\n"
             "文件大小 : %u MiB（块大小 4 MiB）\r\n\r\n"
             "顺序写入 : %7.1f MB/s   （%.2f 秒）\r\n"
             "顺序读取 : %7.1f MB/s   （%.2f 秒）\r\n"
             "随机 4K 读 : %7.1f MB/s   （%.0f IOPS，%llu 次读取 / %.1f 秒）\r\n"
             "随机 4K 写 : %7.1f MB/s   （%.0f IOPS，%llu 次写入 / %.1f 秒）\r\n\r\n"
             "存储等级 : ~ %s\r\n"
             "           （或更好——容器内估算%s）\r\n\r\n"
             "吞吐量使用十进制 MB/s（1,000,000 字节）。随机测试固定运行 %.0f 秒，\r\n"
             "在打乱顺序的唯一 4 KiB 位置间读写（与 CPDT 方法一致）。\r\n%s",
             path, file_mib, write_mbps, t_write, read_mbps, t_read,
             rand_mbps, rand_iops, (unsigned long long)rand_ops, t_rand,
             randw_mbps, randw_iops, (unsigned long long)randw_ops, t_randw,
             cls, defeat_cache ? "" : "；改用真实闪存读取可获得基于读速的等级",
             DISK_RAND_SECS, note);
    if (prog) disk_prog(prog, AIO_DISK_PHASE_DONE, 1.0, 0.0, 1000, 0);
    if (out) {
        out->ok = 1;
        out->seq_read_mbps = read_mbps;
        out->seq_write_mbps = write_mbps;
        out->rand_read_mbps = rand_mbps;
        out->rand_write_mbps = randw_mbps;
        out->rand_read_iops = rand_iops;
        out->rand_write_iops = randw_iops;
        snprintf(out->storage_class, sizeof(out->storage_class), "%s", cls);
    }
    return report;
}

// Text-only wrapper (unchanged public contract; menu.c / CLI use this).
char *aio_disk_run(int size_mb, int defeat_cache, aio_disk_progress_fn progress, void *user) {
    return aio_disk_run_ex(size_mb, defeat_cache, progress, user, NULL);
}

// Delete any leftover temp files from a previous run and report how much was freed.
// A normal run already deletes the test file + cache-buster, but if the app was
// closed (or a backend hung and the watchdog killed the process) mid-run, the
// (possibly multi-GB) files can be left behind. This is the manual safety net.
char *aio_disk_cleanup(void) {
    char *report = (char *)malloc(320);
    if (!report) return NULL;

    char dir[MAX_PATH], path[MAX_PATH], buster[MAX_PATH];
    DWORD dn = GetTempPathA(sizeof(dir), dir);
    if (dn == 0 || dn >= sizeof(dir)) strcpy(dir, ".\\");
    snprintf(path, sizeof(path), "%sAIO-Graphics-Test_disk.tmp", dir);
    snprintf(buster, sizeof(buster), "%sAIO-Graphics-Test_buster.tmp", dir);

    const char *files[2] = { path, buster };
    uint64_t freed = 0;
    int deleted = 0;
    for (int i = 0; i < 2; i++) {
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (GetFileAttributesExA(files[i], GetFileExInfoStandard, &fad)) {
            uint64_t sz = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
            if (DeleteFileA(files[i])) { freed += sz; deleted++; }
        }
    }

    if (deleted == 0)
        snprintf(report, 320,
                 "磁盘读写速度\r\n"
                 "=======================\r\n\r\n"
                 "没有发现遗留的临时文件。\r\n\r\n"
                 "正常结束的测试会自动删除文件；只有测试中途被中断（如关闭应用）\r\n"
                 "才需要手动清理。");
    else
        snprintf(report, 320,
                 "磁盘读写速度\r\n"
                 "=======================\r\n\r\n"
                 "已清理 %d 个遗留临时文件，释放 %.1f MiB。\r\n\r\n"
                 "目录：%s",
                 deleted, (double)freed / (1024.0 * 1024.0), dir);
    return report;
}
