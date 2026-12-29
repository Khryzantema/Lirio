/* SPDX-License-Identifier: MIT */
/* Userspace loader for scx_lirio_turbo (Turbo Boost Core-Packing scheduler). */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <bpf/libbpf.h>

typedef uint8_t  u8;
typedef int32_t  s32;
typedef uint32_t u32;

#include "scx_lirio_turbo.skel.h"

#define MAX_CPUS 256

static volatile sig_atomic_t g_exit = 0;

static void on_signal(int sig)
{
    (void)sig;
    g_exit = 1;
}

static int read_int_file(const char *path, int fallback)
{
    FILE *f = fopen(path, "r");
    if (!f) return fallback;
    int v = fallback;
    if (fscanf(f, "%d", &v) != 1) v = fallback;
    fclose(f);
    return v;
}

/* Discover physical cores (1 primary logical CPU per physical core_id/package_id) */
static int discover_physical_primaries(int *out_cpus, int max_out)
{
    int nproc = (int)sysconf(_SC_NPROCESSORS_CONF);
    if (nproc <= 0) nproc = 1;
    if (nproc > MAX_CPUS) nproc = MAX_CPUS;

    int seen_pkg[MAX_CPUS];
    int seen_core[MAX_CPUS];
    int n_phys = 0;

    for (int cpu = 0; cpu < nproc && n_phys < max_out; cpu++) {
        char p_online[128], p_core[128], p_pkg[128];
        if (cpu > 0) {
            snprintf(p_online, sizeof(p_online), "/sys/devices/system/cpu/cpu%d/online", cpu);
            if (read_int_file(p_online, 1) == 0)
                continue;
        }
        snprintf(p_core, sizeof(p_core), "/sys/devices/system/cpu/cpu%d/topology/core_id", cpu);
        snprintf(p_pkg, sizeof(p_pkg), "/sys/devices/system/cpu/cpu%d/topology/physical_package_id", cpu);
        int cid = read_int_file(p_core, cpu);
        int pid = read_int_file(p_pkg, 0);

        int dup = 0;
        for (int j = 0; j < n_phys; j++) {
            if (seen_pkg[j] == pid && seen_core[j] == cid) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            seen_pkg[n_phys] = pid;
            seen_core[n_phys] = cid;
            out_cpus[n_phys] = cpu;
            n_phys++;
        }
    }
    return n_phys;
}

static int default_turbo_cores(int n_phys)
{
    if (n_phys >= 12) return 8;  /* e.g. Xeon E5-2696 v3: packs tasks into 8 physical cores before overflowing */
    if (n_phys >= 8)  return 4;
    if (n_phys >= 4)  return 2;
    return n_phys > 0 ? n_phys : 1;
}

int main(int argc, char **argv)
{
    int requested_cores = 0; /* 0 = auto */
    for (int i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "--cores") == 0 || strcmp(argv[i], "-c") == 0) && i + 1 < argc) {
            requested_cores = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("Usage: %s [--cores N]\n"
                   "  --cores N  Number of physical max-boost turbo cores (0 = auto)\n", argv[0]);
            return 0;
        }
    }

    int primaries[MAX_CPUS];
    int n_phys = discover_physical_primaries(primaries, MAX_CPUS);
    if (n_phys <= 0) {
        fprintf(stderr, "scx_lirio_turbo: no CPUs detected\n");
        return 1;
    }

    int n_turbo = requested_cores > 0 ? requested_cores : default_turbo_cores(n_phys);
    if (n_turbo > n_phys) n_turbo = n_phys;
    if (n_turbo < 1) n_turbo = 1;
    int n_overflow = n_phys - n_turbo;

    struct scx_lirio_turbo_bpf *skel = scx_lirio_turbo_bpf__open();
    if (!skel) {
        fprintf(stderr, "scx_lirio_turbo: failed to open BPF skeleton\n");
        return 1;
    }

    skel->rodata->nr_turbo_cpus = (unsigned int)n_turbo;
    skel->rodata->nr_overflow_cpus = (unsigned int)n_overflow;
    for (int i = 0; i < n_turbo; i++) {
        int cpu = primaries[i];
        skel->rodata->turbo_cpus[i] = cpu;
        if (cpu >= 0 && cpu < MAX_CPUS)
            skel->rodata->is_turbo_cpu[cpu] = 1;
    }
    for (int i = 0; i < n_overflow; i++) {
        skel->rodata->overflow_cpus[i] = primaries[n_turbo + i];
    }

    int err = scx_lirio_turbo_bpf__load(skel);
    if (err) {
        fprintf(stderr, "scx_lirio_turbo: failed to load BPF object: %d (%s)\n", err, strerror(-err));
        scx_lirio_turbo_bpf__destroy(skel);
        return 1;
    }

    struct bpf_link *link = bpf_map__attach_struct_ops(skel->maps.lirio_turbo_ops);
    if (!link) {
        fprintf(stderr, "scx_lirio_turbo: failed to attach sched_ext ops: %s\n", strerror(errno));
        scx_lirio_turbo_bpf__destroy(skel);
        return 1;
    }

    fprintf(stdout, "scx_lirio_turbo: active (%d turbo physical cores, %d overflow physical cores)\n",
            n_turbo, n_overflow);
    fflush(stdout);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    while (!g_exit)
        pause();

    bpf_link__destroy(link);
    scx_lirio_turbo_bpf__destroy(skel);
    return 0;
}
