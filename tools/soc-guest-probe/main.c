// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <3ds.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <netdb.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static FILE *log_file;

static void report(const char *format, ...) {
    va_list args;
    char line[512];
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    puts(line);
    if (log_file) {
        fprintf(log_file, "%s\n", line);
        fflush(log_file);
    }
}

static void attempt(const struct in_addr address, unsigned port, const char *scenario,
                    unsigned iteration) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        report("%s #%u socket_errno=%d", scenario, iteration, errno);
        return;
    }
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        report("%s #%u fcntl_errno=%d", scenario, iteration, errno);
        close(fd);
        return;
    }

    struct sockaddr_in peer = {0};
    peer.sin_family = AF_INET;
    peer.sin_addr = address;
    peer.sin_port = htons((unsigned short)port);

    const int cr = connect(fd, (const struct sockaddr *)&peer, sizeof(peer));
    const int ce = cr < 0 ? errno : 0;
    struct pollfd p = { .fd = fd, .events = POLLOUT };
    int pr = -2, pe = 0, gr = -2, ge = 0, so = 0;
    socklen_t size = sizeof(so);
    if (cr == 0 || ce == EINPROGRESS || ce == EWOULDBLOCK || ce == EALREADY) {
        pr = poll(&p, 1, 4000);
        pe = pr < 0 ? errno : 0;
        // Do not query twice: SO_ERROR may be cleared by the first query.
        if (pr > 0) {
            gr = getsockopt(fd, SOL_SOCKET, SO_ERROR, &so, &size);
            ge = gr < 0 ? errno : 0;
        }
    }

    report("%s #%u connect=%d errno=%d poll=%d poll_errno=%d revents=0x%x",
           scenario, iteration, cr, ce, pr, pe, (unsigned)p.revents);
    report("  getsockopt=%d errno=%d SO_ERROR=%d optlen=%u", gr, ge, so, (unsigned)size);
    // Record the application-visible result, including unexpected flags.
    if (gr == 0 && so == 0 && (p.revents & POLLOUT) &&
        !(p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
        const char out = 'P';
        char in = 0;
        const int sent = send(fd, &out, 1, 0);
        const int se = sent < 0 ? errno : 0;
        struct pollfd read_poll = { .fd = fd, .events = POLLIN };
        const int ready = sent == 1 ? poll(&read_poll, 1, 4000) : -2;
        const int re = ready == -1 ? errno : 0;
        const int received = ready > 0 ? recv(fd, &in, 1, 0) : -2;
        const int rxe = received == -1 ? errno : 0;
        report("  send=%d errno=%d read_poll=%d errno=%d revents=0x%x",
               sent, se, ready, re, (unsigned)read_poll.revents);
        report("  recv=%d errno=%d echo_ok=%d", received, rxe,
               received == 1 && in == out);
    }
    close(fd);
}

// Establish a nonblocking connection without consuming SO_ERROR more than once.
static int open_peer(struct in_addr address, unsigned port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        close(fd);
        return -1;
    }
    struct sockaddr_in peer = {0};
    peer.sin_family = AF_INET;
    peer.sin_addr = address;
    peer.sin_port = htons((unsigned short)port);
    int rc = connect(fd, (struct sockaddr *)&peer, sizeof(peer));
    int ce = rc < 0 ? errno : 0;
    if (rc != 0 && ce != EINPROGRESS && ce != EWOULDBLOCK && ce != EALREADY) {
        close(fd);
        return -1;
    }
    return fd;
}

static int check_connected(int fd, short events) {
    int error = -1;
    socklen_t len = sizeof(error);
    return (events & POLLOUT) && !(events & (POLLERR | POLLHUP | POLLNVAL)) &&
           getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) == 0 && error == 0;
}

static int wait_connected(int fd) {
    struct pollfd p = {.fd = fd, .events = POLLOUT};
    return fd >= 0 && poll(&p, 1, 4000) > 0 && check_connected(fd, p.revents);
}

static void extended(struct in_addr address, unsigned port) {
    struct addrinfo hints = {0}, *answers = NULL;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    int dns = getaddrinfo("localhost", NULL, &hints, &answers);
    int loopback = 0;
    if (dns == 0) {
        for (struct addrinfo *it = answers; it; it = it->ai_next) {
            if (it->ai_family == AF_INET && it->ai_addrlen >= sizeof(struct sockaddr_in)) {
                const struct sockaddr_in *a = (const struct sockaddr_in *)it->ai_addr;
                if ((ntohl(a->sin_addr.s_addr) >> 24) == 127) loopback = 1;
            }
        }
    }
    if (answers) freeaddrinfo(answers);
    report("extended dns_result=%d loopback=%d", dns, loopback);

    int a = open_peer(address, port), b = open_peer(address, port);
    int parallel = 0, received_mask = 0;
    if (a >= 0 && b >= 0) {
        struct pollfd fds[2] = {{.fd=a, .events=POLLOUT}, {.fd=b, .events=POLLOUT}};
        int connected = 0;
        for (int round = 0; round < 2 && connected != 3; ++round) {
            if (poll(fds, 2, 4000) <= 0) break;
            for (int i = 0; i < 2; ++i) {
                if (!(connected & (1 << i)) && fds[i].revents &&
                    check_connected(fds[i].fd, fds[i].revents)) {
                    connected |= 1 << i;
                    fds[i].events = 0;
                }
            }
        }
        if (connected == 3 && send(a, "A", 1, 0) == 1 && send(b, "B", 1, 0) == 1) {
            fds[0] = (struct pollfd){.fd=a, .events=POLLIN};
            fds[1] = (struct pollfd){.fd=b, .events=POLLIN};
            // The host leaves both peers open until the guest closes them.
            // Each response has a different byte so misrouting cannot pass.
            for (int round = 0; round < 4 && received_mask != 3; ++round) {
                if (poll(fds, 2, 4000) <= 0) break;
                for (int i = 0; i < 2; ++i) {
                    if (!(received_mask & (1 << i)) && (fds[i].revents & POLLIN)) {
                        char byte = 0;
                        if (recv(fds[i].fd, &byte, 1, 0) == 1 && byte == 'A' + i) {
                            received_mask |= 1 << i;
                            fds[i].events = 0;
                        }
                    }
                }
            }
            parallel = received_mask == 3;
        }
    }
    if (a >= 0) close(a);
    if (b >= 0) close(b);
    report("extended parallel=%d received_mask=%d", parallel, received_mask);

    int fd = open_peer(address, port);
    int eof = 0, read_result = -2, read_error = 0;
    if (wait_connected(fd) && send(fd, "X", 1, 0) == 1) {
        struct pollfd p = {.fd=fd, .events=POLLIN};
        if (poll(&p, 1, 4000) > 0) {
            char byte;
            read_result = recv(fd, &byte, 1, 0);
            read_error = read_result < 0 ? errno : 0;
            eof = read_result == 0;
        }
    }
    if (fd >= 0) close(fd);
    report("extended eof=%d recv=%d errno=%d", eof, read_result, read_error);

    fd = open_peer(address, port);
    int recovered = 0;
    if (wait_connected(fd) && send(fd, "R", 1, 0) == 1) {
        struct pollfd p = {.fd=fd, .events=POLLIN};
        char byte = 0;
        recovered = poll(&p, 1, 4000) > 0 && recv(fd, &byte, 1, 0) == 1 && byte == 'R';
    }
    if (fd >= 0) close(fd);
    report("extended recovery=%d", recovered);
}

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);
    log_file = fopen("sdmc:/soc-guest-probe.log", "w");
    char ip[64];
    unsigned refused_port, echo_port, extended_port = 0;
    FILE *config = fopen("sdmc:/soc-probe.cfg", "r");
    struct in_addr address;
    const int parsed = config ? fscanf(config, "%63s %u %u %u", ip, &refused_port, &echo_port, &extended_port) : 0;
    if (config) fclose(config);
    if ((parsed != 3 && parsed != 4) || extended_port > 65535 || refused_port == 0 || refused_port > 65535 ||
        echo_port == 0 || echo_port > 65535 || inet_pton(AF_INET, ip, &address) != 1) {
        report("Expected soc-probe.cfg: IPv4 refused_port echo_port");
    } else {
        const u32 buffer_size = 0x100000;
        u32 *buffer = memalign(0x1000, buffer_size);
        if (!buffer) {
            report("SOC buffer allocation failed");
        } else {
            Result result = socInit(buffer, buffer_size);
            if (R_FAILED(result)) {
                report("socInit failed: 0x%08lx", (unsigned long)result);
            } else {
                for (unsigned i = 1; i <= 5 && aptMainLoop(); ++i) {
                    attempt(address, refused_port, "refused", i);
                    attempt(address, echo_port, "echo", i);
                }
                if (extended_port != 0) extended(address, extended_port);
                socExit();
            }
            free(buffer);
        }
    }
    report("Finished. START to exit.");
    if (log_file) fclose(log_file);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    return 0;
}
