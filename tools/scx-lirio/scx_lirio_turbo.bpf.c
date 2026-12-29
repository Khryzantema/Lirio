/* SPDX-License-Identifier: GPL-2.0 */
/*
 * scx_lirio_turbo — Turbo Boost Core-Packing sched_ext scheduler for Lírio Linux.
 *
 * Keeps active tasks packed onto the first N physical turbo cores (1 thread per
 * physical core, avoiding SMT contention) so the CPU holds its maximum single/few-core
 * turbo frequency (e.g. 3.8 GHz on Xeon E5-2696 v3 up to 4 cores). When all N turbo
 * cores are busy, tasks seamlessly overflow to the remaining physical cores, and
 * finally to SMT siblings under full saturation.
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
#define MAX_CPUS   256
#define SLICE_NS   3000000ULL /* 3 ms for snappy desktop & gaming responsiveness */

/* Populated by userspace loader from sysfs CPU topology */
const volatile u32 nr_turbo_cpus = 4;
const volatile u32 nr_overflow_cpus = 0;
const volatile s32 turbo_cpus[MAX_CPUS] = {};
const volatile s32 overflow_cpus[MAX_CPUS] = {};
const volatile u8  is_turbo_cpu[MAX_CPUS] = {};

s32 BPF_STRUCT_OPS(lirio_turbo_select_cpu, struct task_struct *p, s32 prev_cpu, u64 wake_flags)
{
    u32 i;
    (void)wake_flags;

    /* 1. Fast path: keep task on its previous turbo core if it is idle */
    if (prev_cpu >= 0 && prev_cpu < MAX_CPUS && is_turbo_cpu[prev_cpu]) {
        if (bpf_cpumask_test_cpu(prev_cpu, p->cpus_ptr) &&
            scx_bpf_test_and_clear_cpu_idle(prev_cpu)) {
            scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, 0);
            return prev_cpu;
        }
    }

    /* 2. Tier 1: pick any idle physical core inside the max-boost turbo group */
    #pragma clang loop unroll(disable)
    for (i = 0; i < MAX_CPUS; i++) {
        if (i >= nr_turbo_cpus)
            break;
        s32 cpu = turbo_cpus[i];
        if (cpu < 0 || cpu >= MAX_CPUS)
            continue;
        if (bpf_cpumask_test_cpu(cpu, p->cpus_ptr) &&
            scx_bpf_test_and_clear_cpu_idle(cpu)) {
            scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, 0);
            return cpu;
        }
    }

    /* 3. Tier 2 (Overflow): turbo cores saturated -> spill to other physical cores */
    #pragma clang loop unroll(disable)
    for (i = 0; i < MAX_CPUS; i++) {
        if (i >= nr_overflow_cpus)
            break;
        s32 cpu = overflow_cpus[i];
        if (cpu < 0 || cpu >= MAX_CPUS)
            continue;
        if (bpf_cpumask_test_cpu(cpu, p->cpus_ptr) &&
            scx_bpf_test_and_clear_cpu_idle(cpu)) {
            scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, 0);
            return cpu;
        }
    }

    /* 4. Tier 3: all physical cores busy -> use any idle SMT sibling */
    s32 idle = scx_bpf_pick_idle_cpu(p->cpus_ptr, 0);
    if (idle >= 0) {
        scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, 0);
        return idle;
    }

    return prev_cpu;
}

void BPF_STRUCT_OPS(lirio_turbo_enqueue, struct task_struct *p, u64 enq_flags)
{
    if (p->nr_cpus_allowed == 1) {
        scx_bpf_dsq_insert(p, SCX_DSQ_LOCAL, SLICE_NS, enq_flags);
        return;
    }
    scx_bpf_dsq_insert(p, SHARED_DSQ, SLICE_NS, enq_flags);
}

void BPF_STRUCT_OPS(lirio_turbo_dispatch, s32 cpu, struct task_struct *prev)
{
    (void)cpu;
    (void)prev;
    scx_bpf_dsq_move_to_local(SHARED_DSQ);
}

s32 BPF_STRUCT_OPS_SLEEPABLE(lirio_turbo_init)
{
    return scx_bpf_create_dsq(SHARED_DSQ, -1);
}

void BPF_STRUCT_OPS(lirio_turbo_exit, struct scx_exit_info *ei)
{
    (void)ei;
}

SEC(".struct_ops.link")
struct sched_ext_ops lirio_turbo_ops = {
    .select_cpu = (void *)lirio_turbo_select_cpu,
    .enqueue    = (void *)lirio_turbo_enqueue,
    .dispatch   = (void *)lirio_turbo_dispatch,
    .init       = (void *)lirio_turbo_init,
    .exit       = (void *)lirio_turbo_exit,
    .flags      = SCX_OPS_KEEP_BUILTIN_IDLE,
    .name       = "lirio_turbo",
};
