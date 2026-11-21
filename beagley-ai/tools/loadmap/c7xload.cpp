// c7xload: one line a second for each remote core the vision-apps firmware reports: name and load in percent.
// Built on the board against the SDK's own libraries (build line in run.sh). The same calls as the SDK's
// scripts/perf_stats tool, printed as plain lines instead of a screen.
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
extern "C" {
#include <utils/app_init/include/app_init.h>
#include <utils/perf_stats/include/app_perf_stats.h>
#include <utils/ipc/include/app_ipc.h>
}
static volatile int stop_now = 0;
static void on_sig(int) { stop_now = 1; }
int main(int argc, char **argv) {
    int secs = argc > 1 ? atoi(argv[1]) : 60;
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig);
    if (appInit() < 0) { perror("appInit failed"); return 1; }
    appPerfStatsResetAll();
    for (int i = 0; i < secs && !stop_now; i++) {
        sleep(1);
        struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        for (int id = 0; id < APP_IPC_CPU_MAX; id++) {
            app_perf_stats_cpu_load_t l;
            if (appIpcIsCpuEnabled(id) && appPerfStatsCpuLoadGet(id, &l) == 0)
                printf("%ld.%03ld %s %u.%02u\n", (long)ts.tv_sec, ts.tv_nsec / 1000000, appIpcGetCpuName(id), l.cpu_load / 100, l.cpu_load % 100);
        }
        if (i == secs - 1 || i % 30 == 29) appPerfStatsHwaLoadPrintAll();
        appPerfStatsResetAll();
        fflush(stdout);
    }
    appDeInit();
    return 0;
}
