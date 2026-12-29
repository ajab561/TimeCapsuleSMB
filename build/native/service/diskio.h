#ifndef TC_DISKIO_H
#define TC_DISKIO_H
#include "../common/platform.h"

/* What the disks did during a stall (stuck.h), from the kernel's transfer
 * counters (hw.iostats). A stall snapshot shows what every process waits for,
 * but a disk that stopped answering and a kernel that stopped asking it look
 * the same there. Here a transfer that stays in flight means the disk, or its
 * driver; an idle disk means the kernel.
 *
 * One sysctl into static buffers: no fork, no allocation, and it never waits
 * for the disk. */

/* Whole disks followed: the internal one and USB ones. Their partitions (dkN)
 * have counters of their own, which only repeat these. */
#define TC_DISKIO_MAX 8
#define TC_DISKIO_NAME 16
/* A wait this short is not yet a stall: the counters taken while there is
 * none longer are what a stall is measured from. */
#define TC_DISKIO_CALM_MS 2000

struct tc_diskio_disk {
    char name[TC_DISKIO_NAME];
    int busy;                /* transfers in flight */
    uint64_t reads, read_bytes, writes, written_bytes;
    uint64_t busy_ms;        /* time with a transfer in flight, the one in flight now included */
    uint64_t since_ms;       /* since the last transfer finished, or the first in flight began */
};
struct tc_diskio {
    long long at; /* ms on the manager's clock; 0: never read */
    size_t count;
    struct tc_diskio_disk disks[TC_DISKIO_MAX];
};
/* Read them now, at `now` on the manager's (monotonic) clock. */
int tc_diskio_read(struct tc_diskio *out, long long now);
/* What the i-th disk of now did since before, cut at size:
 *   wd0 in 134 s: read 2 (32 KB), wrote 40 (640 KB), busy 134 s, 1 in flight and none finished for 21 s
 *   sd0 in 134 s: read 0 (0 KB), wrote 0 (0 KB), busy 0 s, idle for 900 s
 * A disk that before does not list was attached since: 0 when it has nothing
 * to compare, else 1. */
int tc_diskio_line(char *out, size_t size, const struct tc_diskio *before, const struct tc_diskio *now, size_t i);
#endif
