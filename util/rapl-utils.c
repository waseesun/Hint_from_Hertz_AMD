/* Inspired by http://web.eece.maine.edu/~vweaver/projects/rapl/rapl-read.c */

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "msr-utils.h"
#include "rapl-utils.h"

//* Previous Intel implementation

// #define MSR_RAPL_POWER_UNIT 0x606

// /* Package RAPL Domain */
// #define MSR_PKG_RAPL_POWER_LIMIT 0x610
// #define MSR_PKG_ENERGY_STATUS 0x611
// #define MSR_PKG_PERF_STATUS 0x613
// #define MSR_PKG_POWER_INFO 0x614

// /* PP0 RAPL Domain */
// #define MSR_PP0_POWER_LIMIT 0x638
// #define MSR_PP0_ENERGY_STATUS 0x639
// #define MSR_PP0_POLICY 0x63A
// #define MSR_PP0_PERF_STATUS 0x63B

// /* PP1 RAPL Domain, may reflect to uncore devices */
// #define MSR_PP1_POWER_LIMIT 0x640
// #define MSR_PP1_ENERGY_STATUS 0x641
// #define MSR_PP1_POLICY 0x642

// /* DRAM RAPL Domain */
// #define MSR_DRAM_POWER_LIMIT 0x618
// #define MSR_DRAM_ENERGY_STATUS 0x619
// #define MSR_DRAM_PERF_STATUS 0x61B
// #define MSR_DRAM_POWER_INFO 0x61C

// /* PSYS RAPL Domain */
// #define MSR_PLATFORM_ENERGY_STATUS 0x64d

// static double cpu_energy_unit, dram_energy_unit;

// /*
//  * Needs to be called before calling rapl_msr
//  * TODO: needs to be adjusted to work on different CPUs
//  */
// int set_rapl_units(int core_ID)
// {
// 	long long result;

// 	result = my_rdmsr_on_cpu(core_ID, MSR_RAPL_POWER_UNIT);
// 	cpu_energy_unit = pow(0.5, (double)((result >> 8) & 0x1f));

// 	// FIXME: Change this code to detect CPU family
// 	// On Haswell EP and Knights Landing the DRAM units
// 	// differ from the CPU ones.
// 	if (0) {
// 		dram_energy_unit = pow(0.5, (double)16);
// 	} else {
// 		dram_energy_unit = cpu_energy_unit;
// 	}

// 	return 0;
// }

// /*
//  * Types:
//  *     0 = MSR_PKG_ENERGY_STATUS
//  *     1 = MSR_PP0_ENERGY_STATUS
//  *     2 = MSR_PP1_ENERGY_STATUS
//  *     3 = MSR_DRAM_ENERGY_STATUS
//  *     4 = MSR_PLATFORM_ENERGY_STATUS
//  */
// double rapl_msr(int core_ID, int type)
// {
// 	double power = 0;
// 	long long result;

// 	// Package Energy
// 	if (type == PKG_ENERGY) {
// 		result = my_rdmsr_on_cpu(core_ID, MSR_PKG_ENERGY_STATUS);
// 		power = (double)result * cpu_energy_unit;
// 	}

// 	// PP0 energy
// 	// Not available on Knights*
// 	// Always returns zero on Haswell-EP?
// 	if (type == PP0_ENERGY) {
// 		result = my_rdmsr_on_cpu(core_ID, MSR_PP0_ENERGY_STATUS);
// 		power = (double)result * cpu_energy_unit;
// 	}

// 	// PP1 energy
// 	// not available on *Bridge-EP
// 	if (type == PP1_ENERGY) {
// 		result = my_rdmsr_on_cpu(core_ID, MSR_PP1_ENERGY_STATUS);
// 		power = (double)result * cpu_energy_unit;
// 	}

// 	// Updated documentation (but not the Vol3B) says Haswell and
// 	// Broadwell have DRAM support too
// 	if (type == DRAM_ENERGY) {
// 		result = my_rdmsr_on_cpu(core_ID, MSR_DRAM_ENERGY_STATUS);
// 		power = (double)result * dram_energy_unit;
// 	}

// 	// Skylake and newer for Psys
// 	if (type == PLATFORM_ENERGY) {
// 		result = my_rdmsr_on_cpu(core_ID, MSR_PLATFORM_ENERGY_STATUS);
// 		power = (double)result * cpu_energy_unit;
// 	}

// 	return power;
// }

// * AMD Implementation

/*
  * AMD Family 19h Model 21h specific RAPL registers
  */ 
#define MSR_AMD_RAPL_POWER_UNIT    0xC0010299
#define MSR_AMD_CORE_ENERGY_STATUS 0xC001029A
#define MSR_AMD_PKG_ENERGY_STATUS  0xC001029B

static double cpu_energy_unit;

/*
  * Needs to be called before calling rapl_msr
  * AMD RAPL Power Unit used and DRAM ommitted
  */
int set_rapl_units(int core_ID)
{
    uint64_t result;

	result = my_rdmsr_on_cpu(core_ID, MSR_AMD_RAPL_POWER_UNIT);
	cpu_energy_unit = pow(0.5, (double)((result >> 8) & 0x1f));

	return 0;
}

/*
 * AMD Family 19h Model 21h:
 * Read differences with 32-bit counter rollover handling.
 *
 * Types:
 *     0 = MSR_AMD_PKG_ENERGY_STATUS
 *     1 = MSR_AMD_CORE_ENERGY_STATUS
 *     2 = Aggregate MSR_AMD_CORE_ENERGY_STATUS across six physical cores
 */
double rapl_msr(int core_ID, int type)
{
    static int pkg_initialized = 0;
    static uint32_t previous_pkg = 0;

    static int core_initialized[12] = {0};
    static uint32_t previous_core[12] = {0};

    static int aggregate_initialized = 0;
    static uint32_t previous_aggregate[6] = {0};

    uint64_t result;
    uint32_t current_raw;
    uint32_t delta_counts;
    uint64_t total_delta_counts = 0;

    // Package Energy Delta
    if (type == PKG_ENERGY) {
        result = my_rdmsr_on_cpu(core_ID, MSR_AMD_PKG_ENERGY_STATUS);
        current_raw = (uint32_t)(result & 0xFFFFFFFFULL);

        if (!pkg_initialized) {
            previous_pkg = current_raw;
            pkg_initialized = 1;
            return 0.0;
        }

        delta_counts = current_raw - previous_pkg;
        previous_pkg = current_raw;

        return (double)delta_counts * cpu_energy_unit;
    }

    // Single Core Energy Delta
    if (type == CORE_ENERGY) {
        if (core_ID < 0 || core_ID >= 12) {
            return 0.0;
        }

        result = my_rdmsr_on_cpu(core_ID,MSR_AMD_CORE_ENERGY_STATUS);
        current_raw = (uint32_t)(result & 0xFFFFFFFFULL);

        if (!core_initialized[core_ID]) {
            previous_core[core_ID] = current_raw;
            core_initialized[core_ID] = 1;
            return 0.0;
        }

        delta_counts = current_raw - previous_core[core_ID];
        previous_core[core_ID] = current_raw;

        return (double)delta_counts * cpu_energy_unit;
    }

    // Aggregate Energy Delta Across Six Physical Cores
    if (type == CORE_ENERGY_AGGREGATE) {

        static const int physical_core_cpus[6] = {0, 1, 2, 3, 4, 5};

        uint32_t current_core[6];

        for (int i = 0; i < 6; i++) {
            result = my_rdmsr_on_cpu(physical_core_cpus[i],MSR_AMD_CORE_ENERGY_STATUS);
            current_core[i] = (uint32_t)(result & 0xFFFFFFFFULL);
        }

        // Establishes the baseline for all six cores.
        if (!aggregate_initialized) {
            for (int i = 0; i < 6; i++) {
                previous_aggregate[i] = current_core[i];
            }

            aggregate_initialized = 1;
            return 0.0;
        }

        // Calculate rollover-safe delta independently for each core.
        for (int i = 0; i < 6; i++) {
            delta_counts = current_core[i] - previous_aggregate[i];
            total_delta_counts += delta_counts;
            previous_aggregate[i] = current_core[i];
        }

        return (double)total_delta_counts * cpu_energy_unit;
    }

    return 0.0;
}