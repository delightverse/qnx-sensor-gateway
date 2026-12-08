/*
 * DEMO ONLY (branch demo/planted-problems, never merged): a "temporary" diagnostics
 * listener of the kind that slips into releases. It answers anyone on port 9000 and is
 * built without exploit mitigations. qnx-security-pipeline should flag both.
 */
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void)
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(9000);
    bind(s, (struct sockaddr *)&sa, sizeof sa);
    listen(s, 4);
    for (;;) {
        int c = accept(s, NULL, NULL);
        const char msg[] = "sensor-gateway diag: ok\n";
        write(c, msg, sizeof msg - 1);
        close(c);
    }
}
