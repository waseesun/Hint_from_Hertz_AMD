#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../util/freq-utils.h"
#include "../util/msr-utils.h"

#define MSR_AMD_PSTATE0 0xC0010064
#define MSR_AMD_MPERF   0x000000e7
#define MSR_AMD_APERF   0x000000e8

int main(int argc, char **argv)
{
    int cpu = 2;
    uint64_t p0, aperf, mperf;
    unsigned int fid, did;
    uint32_t measured_khz, sysfs_khz;

    if (argc > 1) cpu = atoi(argv[1]);
    if (cpu < 0) {
        fprintf(stderr, "Usage: %s [cpu_id >= 0]\n", argv[0]);
        return 2;
    }

    p0 = my_rdmsr_on_cpu(cpu, MSR_AMD_PSTATE0);
    aperf = my_rdmsr_on_cpu(cpu, MSR_AMD_APERF);
    mperf = my_rdmsr_on_cpu(cpu, MSR_AMD_MPERF);
    fid = (unsigned int)(p0 & 0xff);
    did = (unsigned int)((p0 >> 8) & 0x3f);

    printf("CPU %d MSR read test\n", cpu);
    printf("P0 MSR      : 0x%016" PRIx64 "\n", p0);
    printf("P0 enabled  : %s\n", (p0 & (1ULL << 63)) ? "yes" : "no");
    printf("P0 FID / DID: %u / %u\n", fid, did);
    printf("APERF       : 0x%016" PRIx64 "\n", aperf);
    printf("MPERF       : 0x%016" PRIx64 "\n", mperf);

    if (set_frequency_units(cpu) != 0) {
        fprintf(stderr, "Could not initialize AMD P0 reference frequency.\n");
        return 1;
    }
    printf("P0 reference: %u kHz\n", maximum_frequency);

    measured_khz = frequency_msr(cpu);
    printf("APERF/MPERF effective frequency: %u kHz\n", measured_khz);

    sysfs_khz = frequency_cpufreq(cpu);
    printf("scaling_cur_freq: %u kHz\n", sysfs_khz);

    if (measured_khz == 0) {
        fprintf(stderr, "Warning: no usable MPERF delta was observed. Retry.\n");
        return 1;
    }
    return 0;
}
