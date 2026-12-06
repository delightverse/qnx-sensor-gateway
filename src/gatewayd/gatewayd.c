/*
 * gatewayd: serves the latest sensor reading as JSON over HTTP.
 *
 *   gatewayd [-a address] [-p port]        (default 0.0.0.0:8080)
 *   curl http://<target>:8080/
 *   {"temp_c":21.53,"seq":1234,"period_ms":100,"max_late_us":870}
 *
 * Each request opens and reads /dev/sensor/temp. On QNX that open() and read()
 * are messages to sensord, the resource manager that owns the path, so the
 * gateway needs no shared memory or private protocol with the driver.
 *
 * Deliberately small: one request at a time, bounded buffers, a receive timeout,
 * and only GET / answered. A slow or hostile client cannot hold it forever.
 */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define SENSOR_PATH "/dev/sensor/temp"

static void send_all(int fd, const char *buf, size_t len)
{
    while (len > 0) {
        ssize_t n = send(fd, buf, len, 0);
        if (n <= 0) {
            return;
        }
        buf += n;
        len -= (size_t)n;
    }
}

static void respond(int fd, const char *status, const char *body)
{
    char head[160];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.0 %s\r\nContent-Type: application/json\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                     status, strlen(body));
    if (n > 0 && (size_t)n < sizeof head) {
        send_all(fd, head, (size_t)n);
        send_all(fd, body, strlen(body));
    }
}

/* Read one line from sensord and turn it into JSON. Returns 0 on success. */
static int reading_json(char *out, size_t outlen)
{
    char line[128];
    int fd = open(SENSOR_PATH, O_RDONLY);
    if (fd == -1) {
        return -1;
    }
    ssize_t n = read(fd, line, sizeof line - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    line[n] = '\0';
    double temp;
    unsigned long long seq, late;
    int period;
    if (sscanf(line, "temp_c=%lf seq=%llu period_ms=%d max_late_us=%llu",
               &temp, &seq, &period, &late) != 4) {
        return -1;
    }
    int m = snprintf(out, outlen,
                     "{\"temp_c\":%.2f,\"seq\":%llu,\"period_ms\":%d,\"max_late_us\":%llu}\n",
                     temp, seq, period, late);
    return (m > 0 && (size_t)m < outlen) ? 0 : -1;
}

static void serve(int client)
{
    struct timeval tv = { 2, 0 };
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    char req[512];
    ssize_t n = recv(client, req, sizeof req - 1, 0);
    if (n <= 0) {
        return;
    }
    req[n] = '\0';
    if (strncmp(req, "GET / ", 6) != 0) {
        respond(client, "404 Not Found", "{\"error\":\"only GET / is served\"}\n");
        return;
    }
    char body[192];
    if (reading_json(body, sizeof body) == 0) {
        respond(client, "200 OK", body);
    } else {
        respond(client, "503 Service Unavailable", "{\"error\":\"sensor unavailable\"}\n");
    }
}

int main(int argc, char **argv)
{
    const char *addr = "0.0.0.0";
    long port = 8080;
    int opt;
    while ((opt = getopt(argc, argv, "a:p:")) != -1) {
        if (opt == 'a') {
            addr = optarg;
        } else if (opt == 'p') {
            port = strtol(optarg, NULL, 10);
        } else {
            fprintf(stderr, "usage: gatewayd [-a address] [-p port]\n");
            return EXIT_FAILURE;
        }
    }
    if (port < 1 || port > 65535) {
        fprintf(stderr, "gatewayd: invalid port\n");
        return EXIT_FAILURE;
    }
    signal(SIGPIPE, SIG_IGN);

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, addr, &sa.sin_addr) != 1) {
        fprintf(stderr, "gatewayd: invalid address %s\n", addr);
        return EXIT_FAILURE;
    }

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == -1) {
        perror("gatewayd: socket");
        return EXIT_FAILURE;
    }
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(srv, (struct sockaddr *)&sa, sizeof sa) == -1 || listen(srv, 8) == -1) {
        perror("gatewayd: bind/listen");
        return EXIT_FAILURE;
    }
    fprintf(stderr, "gatewayd: serving %s on http://%s:%ld/\n", SENSOR_PATH, addr, port);

    for (;;) {
        int client = accept(srv, NULL, NULL);
        if (client == -1) {
            if (errno != EINTR) {
                perror("gatewayd: accept");
            }
            continue;
        }
        serve(client);
        close(client);
    }
}
