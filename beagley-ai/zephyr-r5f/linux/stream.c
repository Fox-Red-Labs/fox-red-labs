// Streaming echo test over rpmsg_char. Build on the board: gcc -O2 -pthread -o stream stream.c
// usage: stream /dev/rpmsgN COUNT [SIZE ...]   (default sizes 16 64 256 496)
// Untested draft written without the board: compare the open/ioctl lines with beagley-ai/zephyr-r5f/linux/rpmsg_ping.c and copy its endpoint setup if /dev/rpmsgN does not exist yet.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include <poll.h>

static int fd; static long N; static volatile long back = 0, eagain = 0; static volatile int done = 0; static int size;
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static void *reader(void *a){
  char buf[512]; double last = now();
  while (!done || back < N) {
    struct pollfd p = { fd, POLLIN, 0 };
    int r = poll(&p, 1, 200);
    if (r > 0) { int n = read(fd, buf, sizeof buf); if (n > 0) { back++; last = now(); } }
    if (now() - last > 3.0) break;               // no reply for 3 s: stop counting (lost messages)
  }
  return 0;
}

int main(int argc, char **argv){
  if (argc < 3) { fprintf(stderr, "usage: stream /dev/rpmsgN COUNT [SIZE...]\n"); return 1; }
  N = atol(argv[2]);
  int sizes[16], ns = 0;
  for (int i = 3; i < argc && ns < 16; i++) sizes[ns++] = atoi(argv[i]);
  if (!ns) { int d[] = {16, 64, 256, 496}; memcpy(sizes, d, sizeof d); ns = 4; }
  fd = open(argv[1], O_RDWR | O_NONBLOCK);
  if (fd < 0) { perror("open"); return 2; }
  for (int k = 0; k < ns; k++) {
    size = sizes[k]; back = 0; eagain = 0; done = 0;
    char msg[512]; memset(msg, 'x', sizeof msg);
    pthread_t th; pthread_create(&th, 0, reader, 0);
    double t0 = now(); long sent = 0;
    while (sent < N) {
      int w = write(fd, msg, size);
      if (w == size) sent++;
      else if (w < 0 && (errno == EAGAIN || errno == ENOMEM || errno == ENOSPC)) { eagain++; usleep(50); }
      else if (w < 0) { perror("write"); break; }
    }
    done = 1; pthread_join(th, 0);
    double wall = now() - t0;
    printf("RESULT size=%d msgs_sent=%ld msgs_back=%ld wall_s=%.3f msgs_per_s=%.0f kBps=%.0f lost=%ld eagain=%ld\n",
           size, sent, back, wall, back / wall, back * (double)size / wall / 1000.0, sent - back, eagain);
    fflush(stdout); sleep(2);
  }
  return 0;
}
