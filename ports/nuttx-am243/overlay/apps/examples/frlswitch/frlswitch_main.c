/* Context-switch timing on a Cortex-R5 with the PMU cycle counter, the same two patterns the ThreadX and FreeRTOS
 * measurements on this board use:
 *   yield: two threads of equal priority call sched_yield() in a loop; one yield is one switch.
 *   sem:   a low-priority thread posts a semaphore and waits for the answer; the high-priority thread waits for the
 *          post and answers. One round trip is two switches.
 * Batches of 1000 round trips (or 1000 yields by each thread, 2000 switches), 100 batches; prints the median of the
 * batches in cycles per switch, with the smallest and largest batch.
 */

#include <nuttx/config.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define BATCHES 100
#define PER_BATCH 1000

static sem_t g_req, g_rsp;
static volatile int g_stop;
static uint32_t g_res[BATCHES];

static inline uint32_t cycles(void)
{
  uint32_t v;
  __asm__ volatile ("mrc p15, 0, %0, c9, c13, 0" : "=r"(v));
  return v;
}

static void pmu_start(void)
{
  uint32_t v;
  __asm__ volatile ("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
  v |= 1u | 4u;                         /* enable counters, reset the cycle counter */
  __asm__ volatile ("mcr p15, 0, %0, c9, c12, 0" :: "r"(v));
  __asm__ volatile ("mcr p15, 0, %0, c9, c12, 1" :: "r"(0x80000000u));  /* cycle counter on */
}

static int cmp(const void *a, const void *b)
{
  uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
  return x < y ? -1 : x > y;
}

static void report(const char *name, int switches_per_iter)
{
  qsort(g_res, BATCHES, sizeof(g_res[0]), cmp);
  printf("FRLSWITCH %s median_cycles_per_switch=%lu.%02lu min=%lu.%02lu max=%lu.%02lu batches=%d switches_per_batch=%d\n",
         name,
         (unsigned long)(g_res[BATCHES / 2] * 100ull / (PER_BATCH * switches_per_iter) / 100),
         (unsigned long)(g_res[BATCHES / 2] * 100ull / (PER_BATCH * switches_per_iter) % 100),
         (unsigned long)(g_res[0] * 100ull / (PER_BATCH * switches_per_iter) / 100),
         (unsigned long)(g_res[0] * 100ull / (PER_BATCH * switches_per_iter) % 100),
         (unsigned long)(g_res[BATCHES - 1] * 100ull / (PER_BATCH * switches_per_iter) / 100),
         (unsigned long)(g_res[BATCHES - 1] * 100ull / (PER_BATCH * switches_per_iter) % 100),
         BATCHES, PER_BATCH * switches_per_iter);
}

static void *yielder(void *arg)
{
  int measure = (int)(intptr_t)arg;
  for (int b = 0; !g_stop; b++)
    {
      uint32_t t0 = cycles();
      for (int i = 0; i < PER_BATCH; i++)
        {
          sched_yield();
        }
      if (measure)
        {
          if (b > 0)
            {
              g_res[b - 1] = cycles() - t0;     /* the first batch is warm-up */
            }
          if (b == BATCHES)
            {
              g_stop = 1;
            }
        }
    }
  return NULL;
}

static void *answerer(void *arg)
{
  while (!g_stop)
    {
      sem_wait(&g_req);
      sem_post(&g_rsp);
    }
  return NULL;
}

static pthread_t spawn(void *(*fn)(void *), void *arg, int prio)
{
  pthread_t t; pthread_attr_t at; struct sched_param sp;
  pthread_attr_init(&at);
  sp.sched_priority = prio;
  pthread_attr_setschedparam(&at, &sp);
  pthread_attr_setstacksize(&at, 2048);
  pthread_create(&t, &at, fn, arg);
  return t;
}

int main(int argc, char *argv[])
{
  pthread_t a, b;
  pmu_start();

  /* yield: both at priority 120, above the shell (100), so only these two run; this thread sits above them
   * while it creates them, so that both exist before either runs, then blocks in pthread_join */
  g_stop = 0;
  struct sched_param top = { .sched_priority = 150 };
  sched_setscheduler(0, SCHED_FIFO, &top);
  a = spawn(yielder, (void *)1, 120);
  b = spawn(yielder, (void *)0, 120);
  pthread_join(a, NULL); pthread_join(b, NULL);
  report("yield", 2);

  /* semaphore: this thread (prio 100 raised to 110) posts, the answerer (130) answers */
  g_stop = 0;
  sem_init(&g_req, 0, 0); sem_init(&g_rsp, 0, 0);
  struct sched_param sp = { .sched_priority = 110 };
  sched_setscheduler(0, SCHED_FIFO, &sp);
  b = spawn(answerer, NULL, 130);
  for (int bt = 0; bt < BATCHES + 1; bt++)
    {
      uint32_t t0 = cycles();
      for (int i = 0; i < PER_BATCH; i++)
        {
          sem_post(&g_req);
          sem_wait(&g_rsp);
        }
      if (bt > 0)
        {
          g_res[bt - 1] = cycles() - t0;
        }
    }
  g_stop = 1; sem_post(&g_req);
  pthread_join(b, NULL);
  report("semaphore", 2);
  return 0;
}
