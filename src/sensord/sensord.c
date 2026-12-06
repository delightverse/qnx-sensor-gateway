/*
 * sensord: a QNX resource manager that publishes a sensor reading as a file.
 *
 *   cat /dev/sensor/temp
 *   temp_c=21.53 seq=1234 period_ms=100 max_late_us=870
 *
 * QNX specifics shown here:
 *   - Resource manager framework: the path /dev/sensor/temp is served by this
 *     process; every open() and read() by a client arrives as a message.
 *   - Periodic timer that delivers pulses to a channel, received by a sampling
 *     thread running at a real-time priority (SCHED_FIFO).
 *   - The sampler measures how late each pulse arrives (max_late_us), so timing
 *     behaviour is visible to tests and operators.
 *
 * The sensor is simulated (a slow triangle wave around 21.5 C) so the project
 * runs on QEMU; a real driver would read hardware in sample_once().
 */

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>

#define SENSOR_PATH      "/dev/sensor/temp"
#define PERIOD_MS        100
#define SAMPLER_PRIORITY 21
#define PULSE_CODE_TICK  (_PULSE_CODE_MINAVAIL + 1)

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int32_t  g_centi_c = 2150;   /* last reading, hundredths of a degree */
static uint64_t g_seq;              /* number of samples taken */
static uint64_t g_max_late_us;      /* worst pulse lateness seen */

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

/* Simulated sensor: triangle wave between 19.5 C and 23.5 C, one cycle a minute. */
static int32_t sample_once(uint64_t seq)
{
    const uint64_t half = 300;                  /* samples per half cycle */
    uint64_t pos = seq % (2 * half);
    int64_t step = (pos < half) ? (int64_t)pos : (int64_t)(2 * half - pos);
    return (int32_t)(1950 + (step * 400) / (int64_t)half);
}

static void *sampler(void *arg)
{
    (void)arg;
    int chid = ChannelCreate(0);
    if (chid == -1) {
        perror("sensord: ChannelCreate");
        exit(EXIT_FAILURE);
    }
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) {
        perror("sensord: ConnectAttach");
        exit(EXIT_FAILURE);
    }

    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, SAMPLER_PRIORITY, PULSE_CODE_TICK, 0);
    timer_t timer;
    if (timer_create(CLOCK_MONOTONIC, &ev, &timer) == -1) {
        perror("sensord: timer_create");
        exit(EXIT_FAILURE);
    }
    struct itimerspec its;
    memset(&its, 0, sizeof its);
    its.it_value.tv_nsec = PERIOD_MS * 1000000L;
    its.it_interval.tv_nsec = PERIOD_MS * 1000000L;
    uint64_t next = now_ns() + (uint64_t)PERIOD_MS * 1000000u;
    if (timer_settime(timer, 0, &its, NULL) == -1) {
        perror("sensord: timer_settime");
        exit(EXIT_FAILURE);
    }

    for (;;) {
        struct _pulse pulse;
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1) {
            continue;
        }
        if (pulse.code != PULSE_CODE_TICK) {
            continue;
        }
        uint64_t t = now_ns();
        uint64_t late_us = (t > next) ? (t - next) / 1000u : 0;
        next += (uint64_t)PERIOD_MS * 1000000u;
        if (t > next) {                      /* missed whole periods: resynchronise */
            next = t + (uint64_t)PERIOD_MS * 1000000u;
        }

        pthread_mutex_lock(&g_lock);
        g_centi_c = sample_once(g_seq);
        g_seq++;
        if (late_us > g_max_late_us) {
            g_max_late_us = late_us;
        }
        pthread_mutex_unlock(&g_lock);
    }
    return NULL;
}

/* read(): one line per open file; a second read on the same open returns EOF. */
static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }

    char line[96];
    int len = 0;
    if (ocb->offset == 0) {
        pthread_mutex_lock(&g_lock);
        int32_t c = g_centi_c;
        uint64_t seq = g_seq;
        uint64_t late = g_max_late_us;
        pthread_mutex_unlock(&g_lock);
        len = snprintf(line, sizeof line, "temp_c=%d.%02d seq=%llu period_ms=%d max_late_us=%llu\n",
                       c / 100, abs(c % 100), (unsigned long long)seq, PERIOD_MS,
                       (unsigned long long)late);
        if (len < 0 || (size_t)len >= sizeof line) {
            return EIO;
        }
    }
    size_t nbytes = (size_t)len;
    if (nbytes > msg->i.nbytes) {
        nbytes = msg->i.nbytes;
    }
    if (nbytes > 0) {
        ocb->offset += (off_t)nbytes;
        ocb->attr->flags |= IOFUNC_ATTR_ATIME;
    }
    /* Reply directly: the buffer lives on this stack frame. */
    MsgReply(ctp->rcvid, (long)nbytes, line, nbytes);
    return _RESMGR_NOREPLY;
}

int main(void)
{
    pthread_attr_t pattr;
    struct sched_param sp;
    pthread_attr_init(&pattr);
    pthread_attr_setinheritsched(&pattr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&pattr, SCHED_FIFO);
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = SAMPLER_PRIORITY;
    pthread_attr_setschedparam(&pattr, &sp);
    pthread_t tid;
    int rc = pthread_create(&tid, &pattr, sampler, NULL);
    if (rc != EOK) {
        fprintf(stderr, "sensord: pthread_create: %s\n", strerror(rc));
        return EXIT_FAILURE;
    }

    dispatch_t *dpp = dispatch_create();
    if (dpp == NULL) {
        perror("sensord: dispatch_create");
        return EXIT_FAILURE;
    }
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    iofunc_attr_init(&attr, S_IFNAM | 0444, NULL, NULL);

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;
    if (resmgr_attach(dpp, &rattr, SENSOR_PATH, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) {
        perror("sensord: resmgr_attach " SENSOR_PATH);
        return EXIT_FAILURE;
    }

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (ctp == NULL) {
        perror("sensord: dispatch_context_alloc");
        return EXIT_FAILURE;
    }
    fprintf(stderr, "sensord: serving %s, sampling every %d ms at priority %d\n",
            SENSOR_PATH, PERIOD_MS, SAMPLER_PRIORITY);
    for (;;) {
        dispatch_context_t *next = dispatch_block(ctp);
        if (next == NULL) {
            continue;
        }
        ctp = next;
        dispatch_handler(ctp);
    }
}
