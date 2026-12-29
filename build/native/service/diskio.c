#include "diskio.h"
#if defined(__NetBSD__) && !defined(TC_NATIVE_TEST)
#include <sys/iostat.h>
#include <sys/sysctl.h>
#endif

#if defined(__NetBSD__) || defined(TC_NATIVE_TEST)
/* wdN is ATA, sdN is USB (and SCSI). */
static int whole_disk(const char *name) {
    return (name[0] == 'w' || name[0] == 's') && name[1] == 'd' && isdigit((unsigned char)name[2]);
}

/* stamp_ms: when the last transfer finished, or the first in flight began. */
static void add(struct tc_diskio *out, struct tc_diskio_disk disk, uint64_t stamp_ms) {
    uint64_t now = (uint64_t)out->at;
    /* The kernel's stamp is on the same clock, but may be a tick ahead. */
    disk.since_ms = now > stamp_ms ? now - stamp_ms : 0;
    if (disk.busy > 0)
        disk.busy_ms += disk.since_ms;
    if (out->count < TC_DISKIO_MAX && whole_disk(disk.name))
        out->disks[out->count++] = disk;
}
#endif

#if defined(__NetBSD__) && !defined(TC_NATIVE_TEST)
int tc_diskio_read(struct tc_diskio *out, long long now) {
    /* Room for every disk's partitions too. The kernel fills what fits. */
    static struct io_sysctl stats[48];
    int mib[3] = {CTL_HW, HW_IOSTATS, sizeof(stats[0])};
    size_t length = sizeof(stats), i;
    memset(out, 0, sizeof(*out));
    if (sysctl(mib, 3, stats, &length, NULL, 0) < 0)
        return -1;
    out->at = now;
    for (i = 0; i < length / sizeof(stats[0]); i++) {
        struct tc_diskio_disk disk;
        memset(&disk, 0, sizeof(disk));
        memcpy(disk.name, stats[i].name, sizeof(disk.name) - 1);
        disk.busy = stats[i].busy;
        disk.reads = stats[i].rxfer;
        disk.read_bytes = stats[i].rbytes;
        disk.writes = stats[i].wxfer;
        disk.written_bytes = stats[i].wbytes;
        disk.busy_ms = (uint64_t)stats[i].time_sec * 1000 + stats[i].time_usec / 1000;
        add(out, disk, (uint64_t)stats[i].timestamp_sec * 1000 + stats[i].timestamp_usec / 1000);
    }
    return 0;
}
#elif defined(TC_NATIVE_TEST)
/* The fixture has a line for each disk: NAME BUSY READS READ_BYTES WRITES
 * WRITTEN_BYTES BUSY_MS, then how long ago the kernel's stamp is, in ms. */
int tc_diskio_read(struct tc_diskio *out, long long now) {
    const char *path = getenv("TC_TEST_DISKIO");
    char line[256];
    FILE *stream;
    memset(out, 0, sizeof(*out));
    if (!path) {
        errno = ENOSYS;
        return -1;
    }
    if (!(stream = fopen(path, "r")))
        return -1;
    out->at = now;
    while (fgets(line, sizeof(line), stream)) {
        struct tc_diskio_disk disk;
        unsigned long long reads, read_bytes, writes, written_bytes, busy_ms;
        long long ago;
        memset(&disk, 0, sizeof(disk));
        if (sscanf(line, "%15s %d %llu %llu %llu %llu %llu %lld", disk.name, &disk.busy, &reads, &read_bytes,
                   &writes, &written_bytes, &busy_ms, &ago) != 8)
            continue;
        disk.reads = reads;
        disk.read_bytes = read_bytes;
        disk.writes = writes;
        disk.written_bytes = written_bytes;
        disk.busy_ms = busy_ms;
        add(out, disk, (uint64_t)(now - ago));
    }
    fclose(stream);
    return 0;
}
#else
int tc_diskio_read(struct tc_diskio *out, long long now) {
    (void)now;
    memset(out, 0, sizeof(*out));
    errno = ENOSYS;
    return -1;
}
#endif

/* A disk replugged under the same name starts its counters over. */
static unsigned long long grown(uint64_t before, uint64_t now) {
    return now >= before ? now - before : now;
}

int tc_diskio_line(char *out, size_t size, const struct tc_diskio *before, const struct tc_diskio *now, size_t i) {
    const struct tc_diskio_disk *d = &now->disks[i], *was = NULL;
    size_t j;
    int used;
    if (size)
        out[0] = 0;
    if (!before->at)
        return 0;
    for (j = 0; j < before->count; j++)
        if (!strcmp(before->disks[j].name, d->name))
            was = &before->disks[j];
    if (!was)
        return 0;
    used = snprintf(out, size, "%s in %lld s: read %llu (%llu KB), wrote %llu (%llu KB), busy %llu s, ", d->name,
                    (now->at - before->at) / 1000, grown(was->reads, d->reads),
                    grown(was->read_bytes, d->read_bytes) / 1024, grown(was->writes, d->writes),
                    grown(was->written_bytes, d->written_bytes) / 1024, grown(was->busy_ms, d->busy_ms) / 1000);
    if (used < 0 || (size_t)used >= size)
        return 1;
    if (d->busy > 0)
        snprintf(out + used, size - (size_t)used, "%d in flight and none finished for %llu s", d->busy,
                 (unsigned long long)d->since_ms / 1000);
    else
        snprintf(out + used, size - (size_t)used, "idle for %llu s", (unsigned long long)d->since_ms / 1000);
    return 1;
}
