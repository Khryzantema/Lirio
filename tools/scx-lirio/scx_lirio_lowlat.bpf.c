/* SPDX-License-Identifier: GPL-2.0 */
/*
 * scx_lirio_lowlat — Low-latency global-DSQ sched_ext scheduler for Lírio Linux.
 * Spreads tasks across idle physical cores first (SCX_PICK_IDLE_CORE) with a short
 * 2 ms time slice for low-latency multi-threaded gaming and audio/video workloads.
 */
#include "scx_vmlinux.h"
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

#define BPF_STRUCT_OPS(name, args...) \
    SEC("struct_ops/" #name)          \
    BPF_PROG(name, ##args)

#define BPF_STRUCT_OPS_SLEEPABLE(name, args...) \
    SEC("struct_ops.s/" #name)                  \
    BPF_PROG(name, ##args)

char _license[] SEC("license") = "GPL";

#define SHARED_DSQ 0
#define SLICE_NS   2000000ULL /* 2 ms */

s32 BPF_STRUCT_OPS(lirio_lowlat_select_cpu, struct task_struct *p, s32 prev_cpu, u64 wake_flags)
{
    (void)wake_flags;

    /* Prefer an idle full physical core first, then any idle CPU */
    s32 cpu = scx_bpf_pick_idle_cpu(p->cpus_ptr, SCX_PICK_IDLE_CORE);
    if (cpu < 0)
        cpu = scx_bpf_pick_idle_cpu(p->cpus_ptr, 0);
    if (cpu >= 0) {
        scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, 0);
        return cpu;
    }
    return prev_cpu;
}

void BPF_STRUCT_OPS(lirio_lowlat_enqueue, struct task_struct *p, u64 enq_flags)
{
    if (p->nr_cpus_allowed == 1) {
        scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, enq_flags);
        return;
    }
    scx_bpf_dsq_insert(p, SHARED_DSQ, SLICE_NS, enq_flags);
}

void BPF_STRUCT_OPS(lirio_lowlat_dispatch, s32 cpu, struct task_struct *prev)
{
    (void)cpu;
    (void)prev;
    scx_bpf_dsq_move_to_local(SHARED_DSQ);
}

s32 BPF_STRUCT_OPS_SLEEPABLE(lirio_lowlat_init)
{
    return scx_bpf_create_dsq(SHARED_DSQ, -1);
}

void BPF_STRUCT_OPS(lirio_lowlat_exit, struct scx_exit_info *ei)
{
    (void)ei;
}

SEC(".struct_ops.link")
struct sched_ext_ops lirio_lowlat_ops = {
    .select_cpu = (void *)lirio_lowlat_select_cpu,
    .enqueue    = (void *)lirio_lowlat_enqueue,
    .dispatch   = (void *)lirio_lowlat_dispatch,
    .init       = (void *)lirio_lowlat_init,
    .exit       = (void *)lirio_lowlat_exit,
    .flags      = SCX_OPS_KEEP_BUILTIN_IDLE,
    .name       = "lirio_lowlat",
};
