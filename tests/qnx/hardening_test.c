/*
 * Boot test: the hardening holds on the running system, not only in the build files.
 *   - nothing accepts connections on qconn's port (8000)
 *   - sshd's configuration refuses root login and keyboard-interactive passwords
 */

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define QCONN_PORT  8000
#define SSHD_CONFIG "/system/etc/ssh/sshd_config"

static int port_open(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        return -1;
    }
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int rc = connect(fd, (struct sockaddr *)&sa, sizeof sa);
    int err = errno;
    close(fd);
    if (rc == 0) {
        return 1;
    }
    return err == ECONNREFUSED ? 0 : -1;
}

/* 1 if the file has a line exactly equal to want, 0 if not, -1 if unreadable. */
static int has_line(const char *path, const char *want)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return -1;
    }
    char line[256];
    int found = 0;
    while (fgets(line, sizeof line, f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strcmp(line, want) == 0) {
            found = 1;
            break;
        }
    }
    fclose(f);
    return found;
}

int main(void)
{
    int failed = 0;
    printf("1..3\n");

    int open_ = port_open(QCONN_PORT);
    if (open_ == 0) {
        printf("ok 1 - nothing listens on qconn's port %d (connection refused)\n", QCONN_PORT);
    } else {
        printf("not ok 1 - nothing listens on qconn's port %d (%s)\n", QCONN_PORT,
               open_ == 1 ? "a connection was accepted" : "unexpected error");
        failed = 1;
    }

    const char *want[] = { "PermitRootLogin no", "KbdInteractiveAuthentication no" };
    for (int i = 0; i < 2; i++) {
        int r = has_line(SSHD_CONFIG, want[i]);
        if (r == 1) {
            printf("ok %d - %s: %s\n", i + 2, SSHD_CONFIG, want[i]);
        } else {
            printf("not ok %d - %s: %s (%s)\n", i + 2, SSHD_CONFIG, want[i],
                   r == 0 ? "not set" : "cannot read");
            failed = 1;
        }
    }
    return failed;
}
