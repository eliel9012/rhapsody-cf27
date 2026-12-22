/*
 * A pretend modem for testing dial-up in 86Box.
 *
 * It answers AT commands on one of the VM's serial ports (automation back
 * end), and once dialled it is an Internet provider: PPP on the line, the
 * Mac's own connection (libslirp) behind it.  The caller gets 10.0.3.15.
 *
 *   cc -O2 -o modem modem.c $(pkg-config --cflags --libs slirp)
 *   ./modem /tmp/cf27.sock 2
 *
 * It serves tests, not security: any number and any login get through.
 */
#include <arpa/inet.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <libslirp.h>

typedef unsigned char u8;

static struct sockaddr_un vm = {.sun_family = AF_UNIX};
static int port, online, lcp_up, ipcp_up;
static long at;
static Slirp *slirp;
static const u8 gw[4] = {10, 0, 3, 2}, dns[4] = {10, 0, 3, 3}, peer[4] = {10, 0, 3, 15};
static const u8 mac[6] = {0x52, 0x54, 0, 0x12, 0x34, 0x56};
static unsigned long rx_ip, tx_ip, bad_fcs;

static void note(const char *f, ...)
{
    va_list a;
    va_start(a, f);
    vfprintf(stderr, f, a);
    va_end(a);
    fputc('\n', stderr);
}

/* --- the VM's serial port --- */

static char reply[400000];

/* One connection per request: the VM serves a single client at a time. */
static int ask(const char *fmt, ...)
{
    va_list a;
    int fd, tries = 0;
    while (fd = socket(AF_UNIX, SOCK_STREAM, 0), connect(fd, (void *)&vm, sizeof vm)) {
        close(fd);
        if (++tries == 2000) {
            note("the VM has gone");
            exit(0);
        }
        usleep(5000);
    }
    va_start(a, fmt);
    vdprintf(fd, fmt, a);
    va_end(a);
    FILE *f = fdopen(fd, "r");
    do
        if (!fgets(reply, sizeof reply, f)) {
            note("the VM closed the connection");
            exit(0);
        }
    while (!strstr(reply, "\"ok\""));
    fclose(f);
    return strstr(reply, "\"ok\":true") || strstr(reply, "\"ok\": true");
}

static long field(const char *name)
{
    char *p = strstr(reply, name);
    return p ? strtol(strchr(p, ':') + 1, 0, 10) : -1;
}

static int line_read(u8 *b)
{
    int n = 0;
    unsigned v;
    if (!ask("serial read %d %ld 8192\n", port, at)) {
        note("%s", reply);
        exit(1);
    }
    at = field("\"next\"");
    char *p = strstr(reply, "\"data\"");
    p = strchr(strchr(p, ':'), '"') + 1;
    while (sscanf(p, "%2x", &v) == 1 && *p != '"')
        b[n++] = v, p += 2;
    return n;
}

static void line_write(const u8 *b, int n)
{
    char hex[2 * 512 + 1]; /* the VM takes short request lines only */
    int i, k;
    for (; n > 0; b += k, n -= k) {
        k = n < 512 ? n : 512;
        for (i = 0; i < k; i++)
            sprintf(hex + 2 * i, "%02x", b[i]);
        if (!ask("serial write %d %s\n", port, hex)) {
            note("frame dropped: %s", reply);
            return;
        }
    }
}

static void say(const char *s) { line_write((const u8 *)s, strlen(s)); }

/* --- PPP --- */

static unsigned fcs16(unsigned fcs, const u8 *p, int n)
{
    while (n--) {
        fcs ^= *p++;
        for (int i = 0; i < 8; i++)
            fcs = fcs & 1 ? fcs >> 1 ^ 0x8408 : fcs >> 1;
    }
    return fcs;
}

static void ppp_send(int proto, const u8 *d, int n)
{
    u8 f[2048], out[4096];
    int i, o = 0;
    if (n > 1600)
        return;
    f[0] = 0xff, f[1] = 3, f[2] = proto >> 8, f[3] = proto;
    memcpy(f + 4, d, n);
    unsigned fcs = fcs16(0xffff, f, n += 4) ^ 0xffff;
    f[n++] = fcs, f[n++] = fcs >> 8;
    out[o++] = 0x7e;
    for (i = 0; i < n; i++)
        if (f[i] < 0x20 || f[i] == 0x7d || f[i] == 0x7e)
            out[o++] = 0x7d, out[o++] = f[i] ^ 0x20;
        else
            out[o++] = f[i];
    out[o++] = 0x7e;
    line_write(out, o);
}

static void ctl(int proto, int code, int id, const u8 *d, int n)
{
    u8 p[2048] = {code, id, (n + 4) >> 8, n + 4};
    memcpy(p + 4, d, n);
    ppp_send(proto, p, n + 4);
}

static void hang_up(void)
{
    if (online)
        note("hung up: %lu IP packets from the caller, %lu to it, %lu bad frames", rx_ip, tx_ip, bad_fcs);
    online = lcp_up = ipcp_up = 0;
    ask("serial lines %d 1 1 0 0\n", port);
}

/* Answer a Configure-Request: 1 if everything in it was acceptable. */
static int configure(int proto, int id, const u8 *d, int n)
{
    u8 rej[1500], nak[1500];
    int i, r = 0, k = 0;
    for (i = 0; i + 2 <= n && d[i + 1] >= 2 && i + d[i + 1] <= n; i += d[i + 1]) {
        int t = d[i], l = d[i + 1];
        const u8 *want = t == 3 ? peer : dns;
        if (proto == 0xc021 ? t == 1 || t == 2 || t == 5 : (t == 3 || t == 129 || t == 131) && l == 6) {
            if (proto == 0x8021 && memcmp(d + i + 2, want, 4)) {
                nak[k] = t, nak[k + 1] = 6;
                memcpy(nak + k + 2, want, 4);
                k += 6;
            }
        } else
            memcpy(rej + r, d + i, l), r += l;
    }
    if (r)
        ctl(proto, 4, id, rej, r);
    else if (k)
        ctl(proto, 3, id, nak, k);
    else
        ctl(proto, 2, id, d, n);
    return !r && !k;
}

static void frame(u8 *f, int n)
{
    u8 eth[2048];
    if (n < 6)
        return;
    if (fcs16(0xffff, f, n) != 0xf0b8) {
        bad_fcs++;
        return;
    }
    n -= 2;
    if (f[0] == 0xff && f[1] == 3)
        f += 2, n -= 2;
    int proto = f[0] << 8 | f[1];
    f += 2, n -= 2;
    if (proto == 0x0021) {
        rx_ip++;
        memcpy(eth, "\x52\x55\x0a\x00\x03\x02", 6);
        memcpy(eth + 6, mac, 6);
        eth[12] = 8, eth[13] = 0;
        memcpy(eth + 14, f, n);
        slirp_input(slirp, eth, n + 14);
        return;
    }
    if (proto != 0xc021 && proto != 0x8021) {
        u8 r[2048] = {proto >> 8, proto};
        memcpy(r + 2, f, n);
        ctl(0xc021, 8, 1, r, n + 2);
        note("refused protocol %04x", proto);
        return;
    }
    if (n < 4)
        return;
    int code = f[0], id = f[1], len = (f[2] << 8 | f[3]) - 4;
    if (len < 0 || len > n - 4)
        return;
    switch (code) {
    case 1:
        if (configure(proto, id, f + 4, len)) {
            if (proto == 0xc021)
                ctl(0xc021, 1, 1, (u8 *)"\x02\x06\x00\x00\x00\x00", 6);
            else {
                u8 o[6] = {3, 6, gw[0], gw[1], gw[2], gw[3]};
                ctl(0x8021, 1, 1, o, 6);
            }
        }
        break;
    case 2:
        if (proto == 0xc021 && !lcp_up++)
            note("LCP up");
        if (proto == 0x8021 && !ipcp_up++)
            note("IPCP up: the caller is 10.0.3.15");
        break;
    case 5:
        ctl(proto, 6, id, 0, 0);
        if (proto == 0xc021) {
            usleep(200000);
            hang_up();
        }
        break;
    case 9:
        ctl(proto, 10, id, f + 4, len);
        break;
    }
}

/* --- the Internet side --- */

static int64_t now_ns(void *o) { return clock_gettime_nsec_np(CLOCK_MONOTONIC); }

static struct timer { SlirpTimerCb cb; void *arg; int64_t at; int used; } timers[16];

static void *timer_new(SlirpTimerCb cb, void *arg, void *o)
{
    for (int i = 0; i < 16; i++)
        if (!timers[i].used) {
            timers[i] = (struct timer){cb, arg, -1, 1};
            return &timers[i];
        }
    abort();
}
static void timer_free(void *t, void *o) { ((struct timer *)t)->used = 0; }
static void timer_mod(void *t, int64_t ms, void *o) { ((struct timer *)t)->at = ms; }
static void guest_error(const char *m, void *o) { note("slirp: %s", m); }
static void nothing_fd(int fd, void *o) {}
static void nothing(void *o) {}

static slirp_ssize_t to_caller(const void *buf, size_t n, void *o)
{
    const u8 *p = buf;
    if (n >= 42 && p[12] == 8 && p[13] == 6 && p[21] == 1) { /* ARP: say we have it */
        u8 a[42];
        memcpy(a, p + 6, 6), memcpy(a + 6, mac, 6);
        memcpy(a + 12, p + 12, 8);
        a[20] = 0, a[21] = 2;
        memcpy(a + 22, mac, 6), memcpy(a + 28, p + 38, 4), memcpy(a + 32, p + 22, 10);
        if (!memcmp(p + 38, peer, 4))
            slirp_input(slirp, a, 42);
    } else if (n > 14 && p[12] == 8 && p[13] == 0 && ipcp_up) {
        tx_ip++;
        ppp_send(0x0021, p + 14, p[16] << 8 | p[17]);
    }
    return n;
}

static struct pollfd fds[256];
static int nfds;
static int add_poll(int fd, int ev, void *o)
{
    if (nfds == 256)
        return -1;
    fds[nfds] = (struct pollfd){fd, 0, 0};
    if (ev & SLIRP_POLL_IN) fds[nfds].events |= POLLIN;
    if (ev & SLIRP_POLL_OUT) fds[nfds].events |= POLLOUT;
    if (ev & SLIRP_POLL_PRI) fds[nfds].events |= POLLPRI;
    return nfds++;
}
static int get_revents(int i, void *o)
{
    int r = 0, e = i < 0 ? 0 : fds[i].revents;
    if (e & POLLIN) r |= SLIRP_POLL_IN;
    if (e & POLLOUT) r |= SLIRP_POLL_OUT;
    if (e & POLLPRI) r |= SLIRP_POLL_PRI;
    if (e & POLLERR) r |= SLIRP_POLL_ERR;
    if (e & POLLHUP) r |= SLIRP_POLL_HUP;
    return r;
}

/* --- the modem --- */

static void command(char *c)
{
    note("> %s", c);
    if (!(c = strcasestr(c, "AT"))) { /* there may be line noise before it */
        return;
    } else if (strcasestr(c, "ATD")) {
        usleep(700000);
        ask("serial lines %d 1 1 1 0\n", port);
        say("\r\nCONNECT 57600\r\n");
        online = 1;
        rx_ip = tx_ip = bad_fcs = 0;
        note("connected");
    } else
        say("\r\nOK\r\n");
}

int main(int argc, char **argv)
{
    static u8 in[8192], fr[4096];
    char cmd[128];
    int n, fn = 0, esc = 0, cn = 0, over = 0;
    static const SlirpCb cb = {
        .send_packet = to_caller, .guest_error = guest_error, .clock_get_ns = now_ns,
        .timer_new = timer_new, .timer_free = timer_free, .timer_mod = timer_mod,
        .register_poll_fd = nothing_fd, .unregister_poll_fd = nothing_fd, .notify = nothing};
    SlirpConfig cfg = {.version = 1, .in_enabled = 1, .if_mtu = 1500, .if_mru = 1500};

    if (argc != 3)
        return note("usage: modem SOCKET PORT"), 1;
    signal(SIGPIPE, SIG_IGN);
    strlcpy(vm.sun_path, argv[1], sizeof vm.sun_path);
    port = atoi(argv[2]);
    inet_aton("10.0.3.0", &cfg.vnetwork), inet_aton("255.255.255.0", &cfg.vnetmask);
    inet_aton("10.0.3.2", &cfg.vhost), inet_aton("10.0.3.3", &cfg.vnameserver);
    inet_aton("10.0.3.15", &cfg.vdhcp_start);
    slirp = slirp_new(&cfg, &cb, 0);
    if (!ask("serial read %d 0 1\n", port))
        return note("%s", reply), 1;
    at = field("\"pos\"");
    hang_up();
    note("modem ready on COM%d", port);

    for (;;) {
        uint32_t ms = 5;
        nfds = 0;
        slirp_pollfds_fill(slirp, &ms, add_poll, 0);
        int r = poll(fds, nfds, ms < 5 ? ms : 5);
        slirp_pollfds_poll(slirp, r < 0, get_revents, 0);
        for (int i = 0; i < 16; i++)
            if (timers[i].used && timers[i].at >= 0 && timers[i].at <= now_ns(0) / 1000000)
                timers[i].at = -1, timers[i].cb(timers[i].arg);
        n = line_read(in);
        if (online && field("\"dtr\"") == 0) {
            note("the caller dropped DTR");
            hang_up();
            say("\r\nNO CARRIER\r\n");
        }
        for (int i = 0; i < n; i++) {
            u8 c = in[i];
            if (!online) {
                line_write(&c, 1);
                if (c == '\r' && cn) {
                    cmd[cn] = 0, cn = 0;
                    command(cmd);
                    fn = esc = over = 0;
                } else if (c >= ' ' && cn < (int)sizeof cmd - 1)
                    cmd[cn++] = c;
            } else if (c == 0x7e) {
                if (!over)
                    frame(fr, fn);
                fn = esc = over = 0;
            } else if (c == 0x7d)
                esc = 0x20;
            else if (fn < (int)sizeof fr)
                fr[fn++] = c ^ esc, esc = 0;
            else
                over = 1;
        }
    }
}
