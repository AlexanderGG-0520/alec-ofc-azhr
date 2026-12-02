// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version.
#include <3ds.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static void attempt(FILE *log, struct in_addr address, unsigned port, int wait, unsigned n) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    int flags = fd >= 0 ? fcntl(fd, F_GETFL, 0) : -1;
    int nonblock = flags >= 0 ? fcntl(fd, F_SETFL, flags | O_NONBLOCK) : -1;
    if (nonblock < 0) {
        fprintf(log, "setup_failed mode=%s iteration=%u errno=%d\n", wait ? "wait" : "early", n, errno);
        if (fd >= 0) close(fd);
        return;
    }
    struct sockaddr_in peer = {0};
    peer.sin_family = AF_INET;
    peer.sin_addr = address;
    peer.sin_port = htons((unsigned short)port);
    unsigned char payload[82];
    for (unsigned i = 0; i < sizeof(payload); ++i) payload[i] = (unsigned char)i;

    int pr = -2, pe = 0, ge = 0, so = -1, gr = -2, br = -2, be = 0, sr = -2, se = 0;
    socklen_t size = sizeof(so);
    struct pollfd p = {.fd=fd, .events=POLLOUT};
    u64 start = osGetTime();
    int cr = connect(fd, (const struct sockaddr *)&peer, sizeof(peer));
    int ce = cr < 0 ? errno : 0;
    u64 connect_ms = osGetTime() - start, poll_ms = 0, so_ms = 0, send_ms = 0, end_ms = 0;
    if (cr == 0 || ce == EINPROGRESS || ce == EWOULDBLOCK || ce == EALREADY) {
        if (wait) {
            pr = poll(&p, 1, 4000);
            pe = pr < 0 ? errno : 0;
            poll_ms = osGetTime() - start;
        }
        if (!wait || pr > 0) {
            gr = getsockopt(fd, SOL_SOCKET, SO_ERROR, &so, &size);
            ge = gr < 0 ? errno : 0;
            so_ms = osGetTime() - start;
            if (gr == 0 && so == 0 && (!wait || ((p.revents & POLLOUT) &&
                !(p.revents & (POLLERR | POLLHUP | POLLNVAL))))) {
                br = fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
                be = br < 0 ? errno : 0;
                if (br == 0) {
                    send_ms = osGetTime() - start;
                    sr = send(fd, payload, sizeof(payload), 0);
                    se = sr < 0 ? errno : 0;
                    end_ms = osGetTime() - start;
                }
            }
        }
    }
    // No file I/O between connect and send: it could mask the timing race.
    fprintf(log, "mode=%s iteration=%u connect=%d errno=%d connect_ms=%llu "
                 "poll=%d poll_errno=%d revents=0x%x poll_ms=%llu "
                 "getsockopt=%d errno=%d SO_ERROR=%d so_ms=%llu "
                 "blocking=%d blocking_errno=%d send=%d send_errno=%d "
                 "send_begin_ms=%llu send_end_ms=%llu\n",
            wait ? "wait" : "early", n, cr, ce, (unsigned long long)connect_ms,
            pr, pe, (unsigned)p.revents, (unsigned long long)poll_ms,
            gr, ge, so, (unsigned long long)so_ms, br, be, sr, se,
            (unsigned long long)send_ms, (unsigned long long)end_ms);
    fflush(log);
    int echo_ok = 0;
    if (sr == sizeof(payload) && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0) {
        unsigned char received[82];
        unsigned count = 0;
        u64 deadline = osGetTime() + 6000;
        while (count < sizeof(received) && osGetTime() < deadline) {
            struct pollfd r = {.fd=fd, .events=POLLIN};
            if (poll(&r, 1, 500) <= 0) continue;
            int got = recv(fd, received + count, sizeof(received) - count, 0);
            if (got > 0) count += (unsigned)got;
            else if (got == 0 || errno != EWOULDBLOCK) break;
        }
        echo_ok = count == sizeof(payload);
        for (unsigned i = 0; echo_ok && i < count; ++i) echo_ok = received[i] == payload[i];
    }
    fprintf(log, "mode=%s iteration=%u echo_ok=%d\n", wait ? "wait" : "early", n, echo_ok);
    fflush(log);
    close(fd);
}

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);
    FILE *cfg = fopen("sdmc:/soc-pending.cfg", "r");
    FILE *log = fopen("sdmc:/soc-pending.log", "w");
    char ip[64];
    unsigned port = 0;
    struct in_addr address;
    int parsed = cfg ? fscanf(cfg, "%63s %u", ip, &port) : 0;
    if (cfg) fclose(cfg);
    if (log && parsed == 2 && port > 0 && port <= 65535 &&
        inet_pton(AF_INET, ip, &address) == 1) {
        u32 *buffer = memalign(0x1000, 0x100000);
        if (buffer) {
            Result result = socInit(buffer, 0x100000);
            if (R_SUCCEEDED(result)) {
                for (unsigned n = 1; n <= 5 && aptMainLoop(); ++n) {
                    printf("Trial %u/5\n", n);
                    attempt(log, address, port, 0, n);
                    attempt(log, address, port, 1, n);
                }
                socExit();
                fprintf(log, "Finished\n");
            } else fprintf(log, "socInit failed: 0x%08lx\n", (unsigned long)result);
            free(buffer);
        }
    } else puts("Expected soc-pending.cfg: IPv4 port");
    if (log) fclose(log);
    puts("START to exit.");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    return 0;
}
