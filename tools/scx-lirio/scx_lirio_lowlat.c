/* SPDX-License-Identifier: MIT */
/* Userspace loader for scx_lirio_lowlat (Low-Latency Gaming sched_ext scheduler). */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <bpf/libbpf.h>

#include "scx_lirio_lowlat.skel.h"

static volatile sig_atomic_t g_exit = 0;

static void on_signal(int sig)
{
    (void)sig;
    g_exit = 1;
}

int main(void)
{
    struct scx_lirio_lowlat_bpf *skel = scx_lirio_lowlat_bpf__open_and_load();
    if (!skel) {
        fprintf(stderr, "scx_lirio_lowlat: failed to open/load BPF object\n");
        return 1;
    }

    struct bpf_link *link = bpf_map__attach_struct_ops(skel->maps.lirio_lowlat_ops);
    if (!link) {
        fprintf(stderr, "scx_lirio_lowlat: failed to attach sched_ext ops: %s\n", strerror(errno));
        scx_lirio_lowlat_bpf__destroy(skel);
        return 1;
    }

    fprintf(stdout, "scx_lirio_lowlat: active\n");
    fflush(stdout);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    while (!g_exit)
        pause();

    bpf_link__destroy(link);
    scx_lirio_lowlat_bpf__destroy(skel);
    return 0;
}
