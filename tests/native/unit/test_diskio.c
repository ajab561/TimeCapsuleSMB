/* Disk transfer counters (service/diskio.c), read from the host fixture. */
#include "service/diskio.h"
#include <assert.h>

static const char *path;
static void counters(const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static struct tc_diskio at(long long now, const char *text) {
    struct tc_diskio d;
    counters(text);
    assert(!tc_diskio_read(&d, now) && d.at == now);
    return d;
}
static int is(const struct tc_diskio *before, const struct tc_diskio *now, size_t i, const char *want) {
    char line[192];
    int shown = tc_diskio_line(line, sizeof(line), before, now, i);
    if (strcmp(line, want))
        fprintf(stderr, "got  %s\nwant %s\n", line, want);
    return shown == (*want != 0) && !strcmp(line, want);
}

int main(int argc, char **argv) {
    struct tc_diskio none, before, now;
    char small[24];
    assert(argc == 2);
    path = argv[1];
    assert(!setenv("TC_TEST_DISKIO", path, 1));
    memset(&none, 0, sizeof(none));
    assert(tc_diskio_read(&now, 5) == -1 && !now.at && !now.count);

    /* Whole disks only: no wedge, memory disk or name that merely looks so. */
    before = at(1000000, "wd0 0 10 40960 20 81920 5000 100\ndk2 0 9 9 9 9 9 9\nmd0 0 9 9 9 9 9 9\n"
                         "sd1 0 1 512 0 0 10 900000\nwdc0 0 9 9 9 9 9 9\n");
    assert(before.count == 2 && !strcmp(before.disks[0].name, "wd0") && !strcmp(before.disks[1].name, "sd1"));

    /* The disk holds one transfer: the kernel adds its time only at its end. */
    now = at(1134000, "wd0 1 12 73728 60 737280 118000 21000\nsd1 0 1 512 0 0 10 1034000\n");
    assert(is(&before, &now, 0, "wd0 in 134 s: read 2 (32 KB), wrote 40 (640 KB), busy 134 s, "
                                "1 in flight and none finished for 21 s"));
    /* A disk nothing was asked of. */
    assert(is(&before, &now, 1, "sd1 in 134 s: read 0 (0 KB), wrote 0 (0 KB), busy 0 s, idle for 1034 s"));
    /* A transfer already in flight at the start counts from there on. */
    before = at(1000000, "wd0 1 0 0 0 0 0 30000\n");
    now = at(1010000, "wd0 1 0 0 0 0 0 40000\n");
    assert(is(&before, &now, 0, "wd0 in 10 s: read 0 (0 KB), wrote 0 (0 KB), busy 10 s, "
                                "1 in flight and none finished for 40 s"));

    /* Nothing to compare with: never read, or attached since. */
    assert(is(&none, &now, 0, ""));
    now = at(1010000, "sd0 0 5 5 5 5 5 5\n");
    assert(is(&before, &now, 0, ""));
    /* Replugged under its old name: its counters started over. */
    before = at(1000000, "sd0 0 900 921600 900 921600 9000 0\n");
    now = at(1020000, "sd0 0 3 3072 4 4096 2000 1000\n");
    assert(is(&before, &now, 0, "sd0 in 20 s: read 3 (3 KB), wrote 4 (4 KB), busy 2 s, idle for 1 s"));
    /* A stamp a tick ahead of the clock is now. */
    now = at(1020000, "sd0 1 900 921600 900 921600 9000 -10\n");
    assert(now.disks[0].since_ms == 0 && now.disks[0].busy_ms == 9000);
    /* Cut, never overrun; more disks than followed are left out. */
    assert(tc_diskio_line(small, sizeof(small), &before, &now, 0) && strlen(small) == sizeof(small) - 1);
    now = at(1, "wd0 0 0 0 0 0 0 0\nwd1 0 0 0 0 0 0 0\nwd2 0 0 0 0 0 0 0\nwd3 0 0 0 0 0 0 0\nwd4 0 0 0 0 0 0 0\n"
                "wd5 0 0 0 0 0 0 0\nwd6 0 0 0 0 0 0 0\nwd7 0 0 0 0 0 0 0\nwd8 0 0 0 0 0 0 0\n");
    assert(now.count == TC_DISKIO_MAX);
    return 0;
}
