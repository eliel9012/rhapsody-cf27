/*
 * hget: fetch a URL, http or https.
 *
 * usage: hget [-v] [-i] [-C cafile] [-t seconds] URL [file]
 *	-v  show connections, TLS details and speed	-i  show headers
 *
 * Exit status: 0 done, 1 failed, 2 usage, 8 the server answered >= 400.
 */
#include <sys/types.h>
#include <sys/time.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "rhtls.h"

#define MAXURL		4096
#define MAXLINE		8192
#define MAXREDIRECT	10

struct url {
	int https, port;
	char host[256];
	char path[MAXURL];
};

struct conn {
	rhtls *tls;
	int fd;
	char buf[16384];
	int pos, len, err;
	int timeout;
};

static int verbose, show_headers, timeout = 60;
static const char *cafile;
static rhtls_ctx *ctx;

static void
die(const char *a, const char *b)
{
	fprintf(stderr, "hget: %s%s%s\n", a, b ? ": " : "", b ? b : "");
	exit(1);
}

static int
prefix(const char *s, const char *p)
{
	for (; *p; s++, p++) {
		int c = (unsigned char)*s;

		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
		if (c != *p)
			return 0;
	}
	return 1;
}

static void
parse_url(const char *s, struct url *u)
{
	const char *p, *end;
	size_t n;

	/* nothing that could break out of the request line or headers */
	for (p = s; *p; p++)
		if ((unsigned char)*p <= ' ' || *p == 127)
			die("URL has spaces or control characters", NULL);
	if (strlen(s) >= MAXURL - 2)
		die("URL too long", NULL);
	if (prefix(s, "http://")) {
		u->https = 0;
		s += 7;
	} else if (prefix(s, "https://")) {
		u->https = 1;
		s += 8;
	} else if (strstr(s, "://") != NULL)
		die("only http and https", s);
	else
		u->https = 0;
	u->port = u->https ? 443 : 80;
	end = s + strcspn(s, "/?#");
	for (p = s; p < end; p++)
		if (*p == '@' || *p == '[')
			die("user names and IPv6 addresses are not supported",
			    NULL);
	p = memchr(s, ':', end - s);
	n = (p ? p : end) - s;
	if (n == 0 || n >= sizeof u->host)
		die("bad host name in URL", NULL);
	memcpy(u->host, s, n);
	u->host[n] = '\0';
	if (p != NULL && p + 1 < end) {
		u->port = atoi(p + 1);
		if (u->port < 1 || u->port > 65535)
			die("bad port in URL", NULL);
	}
	n = strcspn(end, "#");
	if (n == 0 || *end != '/')
		sprintf(u->path, "/%.*s", (int)n, end);
	else
		sprintf(u->path, "%.*s", (int)n, end);
}

/* Location header against the current URL */
static void
redirect(struct url *u, const char *loc)
{
	static char abs[2 * MAXURL + 600];
	struct url old = *u;
	char *slash;

	if (strlen(loc) >= MAXURL)
		die("redirect too long", NULL);
	if (strstr(loc, "://") != NULL
	    && strstr(loc, "://") < loc + strcspn(loc, "/?#") + 2) {
		parse_url(loc, u);
	} else if (loc[0] == '/' && loc[1] == '/') {
		sprintf(abs, "%s:%s", old.https ? "https" : "http", loc);
		parse_url(abs, u);
	} else {
		if (loc[0] != '/') {
			old.path[strcspn(old.path, "?")] = '\0';
			slash = strrchr(old.path, '/');
			if (loc[0] != '?')
				slash[1] = '\0';
		} else
			old.path[0] = '\0';
		sprintf(abs, "%s://%s:%d%s%s", old.https ? "https" : "http",
		    old.host, old.port, old.path, loc);
		parse_url(abs, u);
	}
	if (old.https && !u->https)
		fprintf(stderr, "hget: warning: redirected from https to"
		    " unencrypted http\n");
}

/* >0 bytes, 0 end, -1 error */
static int
fill(struct conn *c)
{
	int n;

	if (c->pos < c->len)
		return c->len - c->pos;
	if (c->tls != NULL) {
		n = rhtls_read(c->tls, c->buf, sizeof c->buf);
		if (n < 0)
			c->err = 1;
	} else {
		fd_set set;
		struct timeval tv;

		FD_ZERO(&set);
		FD_SET(c->fd, &set);
		tv.tv_sec = c->timeout;
		tv.tv_usec = 0;
		if (select(c->fd + 1, &set, NULL, NULL, &tv) <= 0) {
			c->err = 2;
			return -1;
		}
		n = read(c->fd, c->buf, sizeof c->buf);
		if (n < 0)
			c->err = 3;
	}
	c->pos = 0;
	c->len = n > 0 ? n : 0;
	return n;
}

static const char *
conn_error(struct conn *c)
{
	if (c->err == 1)
		return rhtls_error();
	return c->err == 2 ? "timed out" : "connection lost";
}

static void
read_line(struct conn *c, char *line, int max)
{
	int n = 0;
	char ch;

	for (;;) {
		if (fill(c) <= 0)
			die("incomplete answer", c->err ? conn_error(c) : NULL);
		ch = c->buf[c->pos++];
		if (ch == '\n')
			break;
		if (ch == '\0' || n >= max - 1)
			die("bad or too long line from the server", NULL);
		line[n++] = ch;
	}
	if (n > 0 && line[n - 1] == '\r')
		n--;
	line[n] = '\0';
}

static const char *out_name;
static char part_name[MAXURL];

static void
cleanup(void)
{
	if (part_name[0])
		unlink(part_name);
}

/* copy n bytes of body, or to the end if n < 0 */
static long
copy(struct conn *c, FILE *out, long n)
{
	long total = 0;
	int k;

	while (n != 0) {
		k = fill(c);
		if (k < 0 || (k == 0 && n > 0))
			die("transfer cut short",
			    c->err ? conn_error(c) : NULL);
		if (k == 0)
			break;
		if (n > 0 && k > n)
			k = n;
		if (fwrite(c->buf + c->pos, 1, k, out) != (size_t)k)
			die("write", strerror(errno));
		c->pos += k;
		total += k;
		if (n > 0)
			n -= k;
	}
	return total;
}

static long
chunked(struct conn *c, FILE *out)
{
	char line[MAXLINE], *end;
	long total = 0, n;

	for (;;) {
		read_line(c, line, sizeof line);
		n = strtol(line, &end, 16);
		if (end == line || n < 0 || n > 0x40000000L
		    || (*end && *end != ';' && *end != ' ' && *end != '\t'))
			die("bad chunk size from the server", NULL);
		if (n == 0)
			break;
		total += copy(c, out, n);
		read_line(c, line, sizeof line);
		if (line[0])
			die("bad chunk from the server", NULL);
	}
	do
		read_line(c, line, sizeof line);
	while (line[0]);
	return total;
}

static double
now(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return tv.tv_sec + tv.tv_usec / 1e6;
}

static const char *
value(const char *line, const char *name)
{
	if (!prefix(line, name))
		return NULL;
	line += strlen(name);
	while (*line == ' ' || *line == '\t')
		line++;
	return line;
}

int
main(int argc, char **argv)
{
	static struct url u;
	static struct conn c;
	static char req[MAXURL + 1024], line[MAXLINE], location[MAXURL];
	const char *v;
	FILE *out;
	long length, got;
	int i, status, is_chunked, hops;
	double t0, t1, t2;

	while ((i = getopt(argc, argv, "vit:C:")) != -1)
		switch (i) {
		case 'v': verbose = 1; break;
		case 'i': show_headers = 1; break;
		case 't': timeout = atoi(optarg); break;
		case 'C': cafile = optarg; break;
		default: goto usage;
		}
	argc -= optind;
	argv += optind;
	if (argc < 1 || argc > 2) {
usage:
		fprintf(stderr, "usage: hget [-v] [-i] [-C cafile]"
		    " [-t seconds] URL [file]\n");
		return 2;
	}
	out_name = argc == 2 && strcmp(argv[1], "-") ? argv[1] : NULL;
	parse_url(argv[0], &u);
	atexit(cleanup);

	for (hops = 0; ; hops++) {
		memset(&c, 0, sizeof c);
		c.timeout = timeout;
		t0 = now();
		if (u.https) {
			if (ctx == NULL) {
				ctx = rhtls_ctx_new(cafile);
				if (ctx == NULL)
					die(rhtls_error(), NULL);
				if (verbose)
					fprintf(stderr, "* CA bundle loaded in"
					    " %.2f s\n", now() - t0);
				t0 = now();
			}
			c.tls = rhtls_connect(ctx, u.host, u.port, timeout);
			if (c.tls == NULL)
				die(u.host, rhtls_error());
		} else {
			c.fd = rhtls_tcp(u.host, u.port, timeout);
			if (c.fd < 0)
				die(u.host, rhtls_error());
		}
		t1 = now();
		if (verbose)
			fprintf(stderr, "* %s port %d: connected in %.2f s%s%s\n",
			    u.host, u.port, t1 - t0, c.tls ? ", " : "",
			    c.tls ? rhtls_info(c.tls) : "");

		sprintf(req, "GET %s HTTP/1.1\r\nHost: %s", u.path, u.host);
		if (u.port != (u.https ? 443 : 80))
			sprintf(req + strlen(req), ":%d", u.port);
		strcat(req, "\r\nUser-Agent: hget/1.0 (Rhapsody)\r\nAccept: */*"
		    "\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
		if (c.tls != NULL) {
			if (rhtls_write(c.tls, req, strlen(req)) != 0)
				die(u.host, rhtls_error());
		} else if (write(c.fd, req, strlen(req)) != (int)strlen(req))
			die(u.host, "cannot send the request");

		do {
			read_line(&c, line, sizeof line);
			if (!prefix(line, "http/") || strchr(line, ' ') == NULL)
				die("the server did not answer in HTTP", NULL);
			status = atoi(strchr(line, ' ') + 1);
			if (show_headers || verbose)
				fprintf(stderr, "< %s\n", line);
			length = -1;
			is_chunked = 0;
			location[0] = '\0';
			for (;;) {
				read_line(&c, line, sizeof line);
				if (line[0] == '\0')
					break;
				if (show_headers)
					fprintf(stderr, "< %s\n", line);
				if ((v = value(line, "content-length:")) != NULL)
					length = atol(v);
				else if ((v = value(line,
				    "transfer-encoding:")) != NULL) {
					if (!prefix(v, "chunked"))
						die("unsupported transfer"
						    " encoding", v);
					is_chunked = 1;
				} else if ((v = value(line, "location:")) != NULL
				    && strlen(v) < sizeof location)
					strcpy(location, v);
			}
		} while (status >= 100 && status < 200);

		if ((status == 301 || status == 302 || status == 303
		    || status == 307 || status == 308) && location[0]) {
			if (hops >= MAXREDIRECT)
				die("too many redirects", NULL);
			if (verbose)
				fprintf(stderr, "* redirect to %s\n", location);
			if (c.tls != NULL)
				rhtls_close(c.tls);
			else
				close(c.fd);
			redirect(&u, location);
			continue;
		}
		break;
	}

	if (out_name != NULL) {
		if (strlen(out_name) > sizeof part_name - 16)
			die("file name too long", NULL);
		sprintf(part_name, "%s.part", out_name);
		out = fopen(part_name, "w");
		if (out == NULL)
			die(part_name, strerror(errno));
	} else
		out = stdout;
	if (status == 204 || status == 304)
		got = 0;
	else if (is_chunked)
		got = chunked(&c, out);
	else
		got = copy(&c, out, length);
	if (fflush(out) != 0 || (out_name != NULL && fclose(out) != 0))
		die("write", strerror(errno));
	if (out_name != NULL) {
		if (rename(part_name, out_name) != 0)
			die(out_name, strerror(errno));
		part_name[0] = '\0';
	}
	t2 = now();
	if (verbose)
		fprintf(stderr, "* %ld bytes in %.2f s (%.0f KB/s)%s\n", got,
		    t2 - t1, got / 1024.0 / (t2 - t1 > 0.001 ? t2 - t1 : 0.001),
		    is_chunked ? ", chunked" : "");
	if (c.tls != NULL)
		rhtls_close(c.tls);
	if (status >= 400) {
		fprintf(stderr, "hget: the server answered %d\n", status);
		return 8;
	}
	return 0;
}
