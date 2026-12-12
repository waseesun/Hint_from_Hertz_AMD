#define _GNU_SOURCE
#include <inttypes.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../util/msr-utils.h"
#include "../util/rapl-utils.h"

#define MSR_AMD_RAPL_POWER_UNIT 0xC0010299

static double monotonic_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        perror("clock_gettime");
        exit(1);
    }
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
    int cpu = 2;
    uint64_t unit_msr;
    unsigned int esu;
    double unit_joules;
    double pkg_before, pkg_after, core_before, core_after;
    volatile uint64_t work = 0;
    double start;
    cpu_set_t cpuset;

    if (argc > 1)
        cpu = atoi(argv[1]);
    if (cpu < 0 || cpu >= CPU_SETSIZE) {
        fprintf(stderr, "Usage: %s [online_cpu_id]\n", argv[0]);
        return 2;
    }

    CPU_ZERO(&cpuset);
    CPU_SET(cpu, &cpuset);
    if (sched_setaffinity(0, sizeof(cpuset), &cpuset) != 0) {
        perror("sched_setaffinity (check that this CPU is online and allowed)");
        return 1;
    }

    unit_msr = my_rdmsr_on_cpu(cpu, MSR_AMD_RAPL_POWER_UNIT);
    esu = (unsigned int)((unit_msr >> 8) & 0x1f);
    unit_joules = 1.0 / (double)(1ULL << esu);

    if (set_rapl_units(cpu) != 0) {
        fprintf(stderr, "set_rapl_units() failed.\n");
        return 1;
    }

    pkg_before = rapl_msr(cpu, PKG_ENERGY);
    core_before = rapl_msr(cpu, CORE_ENERGY);

    /* Keep the selected CPU busy for one second to exercise both counters. */
    start = monotonic_seconds();
    while (monotonic_seconds() - start < 1.0)
        work++;

    pkg_after = rapl_msr(cpu, PKG_ENERGY);
    core_after = rapl_msr(cpu, CORE_ENERGY);

    printf("AMD RAPL test on CPU %d\n", cpu);
    printf("RAPL power-unit MSR : 0x%016" PRIx64 "\n", unit_msr);
    printf("Energy Status Unit  : %u (%.12g J/count)\n", esu, unit_joules);
    printf("Package energy      : before %.12f J, after %.12f J, delta %.12f J\n",
           pkg_before, pkg_after, pkg_after - pkg_before);
    printf("Core energy         : before %.12f J, after %.12f J, delta %.12f J\n",
           core_before, core_after, core_after - core_before);
    printf("Work counter        : %" PRIu64 "\n", (uint64_t)work);

    if (pkg_after <= pkg_before || core_after <= core_before) {
        fprintf(stderr,
                "FAIL: one or both energy readings did not increase. "
                "Retry with a valid CPU and check MSR access/counter support.\n");
        return 1;
    }

    puts("PASS: AMD RAPL unit, package counter, and core counter reads are working.");
    return 0;
}
