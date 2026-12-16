# AMD utility tests

The duplicate utilities under `05-ToyExample/Kyber_measurement/util/` were updated identically; this test directory intentionally tests only `util/`.

# AMD Frequency & MSR utility test

This test exercise the AMD P-state reference-frequency initialization and the existing APERF/MPERF reads in the repository-root `util/` directory.

## Build

From the repository root:

```bash
sudo modprobe msr
gcc -O2 -Wall -Wextra -Iutil amd_tests/test_msr_frequency.c \
    util/freq-utils.c util/msr-utils.c -o amd_tests/test_msr_frequency.o
```

## Run

Use a valid online CPU ID (CPU 2 is the default used in the example):

```bash
sudo ./amd_tests/test_msr_frequency.o 2
```

The program reports the AMD P0 MSR, decoded FID/DID, APERF and MPERF values, calculated P0 reference frequency, APERF/MPERF effective frequency, and the kernel `scaling_cur_freq` value. The MSR read requires root access and the `msr` kernel module.

## Expected checks

- P0 should be enabled and FID/DID should be nonzero.
- P0 reference frequency should be plausible for the CPU (Ryzen 5 5600X nominal base reference is about 3,700,000 kHz).
- APERF/MPERF effective frequency should be nonzero and generally in a plausible operating range; it can differ from `scaling_cur_freq` because the measurements are not simultaneous and use different mechanisms.
- A read error, zero effective frequency, or implausible P0 decode means the test has not passed.

Do not compare the two frequency readings for exact equality. Repeat the test a few times under light load.

## AMD RAPL utility test

This test exercises only the repository-root `util/rapl-utils.c` implementation. It reads the AMD RAPL power-unit MSR, initializes the energy unit, pins itself to the selected CPU, then samples package and core energy before and after one second of CPU activity.

Build from the repository root:

```bash
gcc -O2 -Wall -Wextra -Iutil amd_tests/test_amd_rapl.c \
    util/rapl-utils.c util/msr-utils.c -lm -o amd_tests/test_amd_rapl.o
```

Run (replace `2` with an online CPU allowed to the process):

```bash
sudo modprobe msr
sudo ./amd_tests/test_amd_rapl.o 2
```

A successful run prints the RAPL unit register, ESU and joules-per-count, plus package/core readings and deltas, ending with `PASS`. If affinity fails, choose an online CPU permitted by the current cpuset. If either counter does not increase, retry and investigate MSR access or counter support; this is a live hardware test, not a compile-only test.