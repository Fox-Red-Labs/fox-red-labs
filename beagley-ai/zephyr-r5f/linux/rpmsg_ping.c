/* Round-trip latency of small RPMsg messages to the R5F echo endpoint, through /dev/rpmsgN (rpmsg_char).
 * usage: rpmsg_ping /dev/rpmsgN SIZE COUNT [WARMUP] [rawfile]
 * Times write() to read() return with CLOCK_MONOTONIC; checks the echoed bytes; prints min, median, mean, p99, max in us. */
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }

int main(int argc, char **argv)
{
	if (argc < 4) { fprintf(stderr, "usage: %s dev size count [warmup] [raw]\n", argv[0]); return 2; }
	int size = atoi(argv[2]), n = atoi(argv[3]), warm = argc > 4 ? atoi(argv[4]) : 100;
	int fd = open(argv[1], O_RDWR);
	if (fd < 0) { perror("open"); return 1; }
	char *tx = malloc(size + 1), *rx = malloc(size + 512);
	double *us = malloc(sizeof(double) * n);
	int bad = 0, lost = 0, got = 0;
	for (int i = 0; i < n + warm; i++) {
		for (int k = 0; k < size; k++) tx[k] = (char)(i + k);
		double t0 = now_us();
		if (write(fd, tx, size) != size) { perror("write"); return 1; }
		struct pollfd p = {.fd = fd, .events = POLLIN};
		if (poll(&p, 1, 2000) <= 0) { lost++; fprintf(stderr, "lost echo %d\n", i); if (lost > 5) break; continue; }
		int r = read(fd, rx, size + 512);
		double t1 = now_us();
		if (r != size || memcmp(rx, tx, size)) bad++;
		if (i >= warm) us[got++] = t1 - t0;
	}
	qsort(us, got, sizeof(double), cmp);
	double sum = 0; for (int i = 0; i < got; i++) sum += us[i];
	if (got) printf("size=%d n=%d min=%.1f median=%.1f mean=%.1f p99=%.1f max=%.1f us bad=%d lost=%d\n", size, got, us[0],
			us[got / 2], sum / got, us[(int)(got * 0.99)], us[got - 1], bad, lost);
	else printf("size=%d n=0 bad=%d lost=%d\n", size, bad, lost);
	if (argc > 5) { FILE *f = fopen(argv[5], "w"); for (int i = 0; i < got; i++) fprintf(f, "%.1f\n", us[i]); fclose(f); }
	return bad || lost;
}
