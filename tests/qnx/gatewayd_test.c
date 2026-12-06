/*
 * Boot test for gatewayd: an HTTP request to 127.0.0.1:8080 inside the guest
 * (the boot test runs QEMU without a network, so loopback is all there is).
 */

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static int request(const char *req, char *resp, size_t resplen)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        return -1;
    }
    struct timeval tv = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(8080);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) == -1) {
        close(fd);
        return -1;
    }
    send(fd, req, strlen(req), 0);
    size_t got = 0;
    for (;;) {
        ssize_t n = recv(fd, resp + got, resplen - 1 - got, 0);
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
        if (got >= resplen - 1) {
            break;
        }
    }
    resp[got] = '\0';
    close(fd);
    return got > 0 ? 0 : -1;
}

int main(void)
{
    char resp[1024];
    int failed = 0;
    printf("1..3\n");

    if (request("GET / HTTP/1.0\r\n\r\n", resp, sizeof resp) == 0 && strncmp(resp, "HTTP/1.0 200", 12) == 0) {
        printf("ok 1 - GET / answered 200 on 127.0.0.1:8080\n");
    } else {
        printf("not ok 1 - GET / answered 200 on 127.0.0.1:8080\n");
        return 1;
    }

    const char *body = strstr(resp, "\r\n\r\n");
    double temp = 0;
    if (body && sscanf(body + 4, "{\"temp_c\":%lf,", &temp) == 1 && strstr(body, "\"seq\":") &&
        temp >= -40.0 && temp <= 125.0) {
        printf("ok 2 - JSON body with a sensor reading (temp_c=%.2f)\n", temp);
    } else {
        printf("not ok 2 - JSON body with a sensor reading\n");
        failed = 1;
    }

    if (request("POST /x HTTP/1.0\r\n\r\n", resp, sizeof resp) == 0 && strncmp(resp, "HTTP/1.0 404", 12) == 0) {
        printf("ok 3 - anything but GET / is refused (404)\n");
    } else {
        printf("not ok 3 - anything but GET / is refused (404)\n");
        failed = 1;
    }
    return failed;
}
