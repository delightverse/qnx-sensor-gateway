/*
 * Boot test for sensord: reads /dev/sensor/temp twice, half a second apart.
 * Prints TAP and exits 0 only if every check passed. Timing numbers under
 * emulation are reported, never failed on.
 */

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SENSOR_PATH "/dev/sensor/temp"

struct reading {
    double temp_c;
    unsigned long long seq;
    int period_ms;
    unsigned long long max_late_us;
};

static int read_sensor(struct reading *r)
{
    char buf[128];
    int fd = open(SENSOR_PATH, O_RDONLY);
    if (fd == -1) {
        return -1;
    }
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    buf[n] = '\0';
    return sscanf(buf, "temp_c=%lf seq=%llu period_ms=%d max_late_us=%llu",
                  &r->temp_c, &r->seq, &r->period_ms, &r->max_late_us) == 4 ? 0 : -1;
}

int main(void)
{
    int failed = 0;
    struct reading a, b;
    printf("1..3\n");

    if (read_sensor(&a) == 0) {
        printf("ok 1 - %s readable and well-formed (temp_c=%.2f)\n", SENSOR_PATH, a.temp_c);
    } else {
        printf("not ok 1 - %s readable and well-formed\n", SENSOR_PATH);
        printf("1..3 # cannot continue\n");
        return 1;
    }

    if (a.temp_c >= -40.0 && a.temp_c <= 125.0) {
        printf("ok 2 - reading within sensor range (-40..125 C)\n");
    } else {
        printf("not ok 2 - reading within sensor range (got %.2f)\n", a.temp_c);
        failed = 1;
    }

    struct timespec half = { 0, 500000000L };
    nanosleep(&half, NULL);
    if (read_sensor(&b) == 0 && b.seq > a.seq) {
        printf("ok 3 - periodic sampling running (%llu samples in 0.5 s, period %d ms)\n",
               b.seq - a.seq, b.period_ms);
    } else {
        printf("not ok 3 - periodic sampling running (seq did not advance)\n");
        failed = 1;
    }
    printf("# timer lateness so far: max %llu us (informational under emulation)\n", b.max_late_us);
    return failed;
}
