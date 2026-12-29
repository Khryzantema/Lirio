/* SPDX-License-Identifier: MIT */
/* Minimal BPF CO-RE definitions for Linux 6.13–7.x sched_ext schedulers. */
#pragma once

typedef unsigned char __u8;
typedef short int __s16;
typedef short unsigned int __u16;
typedef int __s32;
typedef unsigned int __u32;
typedef long long int __s64;
typedef long long unsigned int __u64;

typedef __u8 u8;
typedef __s16 s16;
typedef __u16 u16;
typedef __s32 s32;
typedef __u32 u32;
typedef __s64 s64;
typedef __u64 u64;
typedef __u16 __be16;
typedef __u32 __be32;
typedef __u32 __wsum;

typedef _Bool bool;
enum { false = 0, true = 1 };

#define __ksym __attribute__((section(".ksyms")))
#define __weak __attribute__((weak))

enum {
    SCX_DSQ_FLAG_BUILTIN  = 1ULL << 63,
    SCX_DSQ_FLAG_LOCAL_ON = 1ULL << 62,
    SCX_DSQ_INVALID       = SCX_DSQ_FLAG_BUILTIN | 0,
    SCX_DSQ_GLOBAL        = SCX_DSQ_FLAG_BUILTIN | 1,
    SCX_DSQ_LOCAL         = SCX_DSQ_FLAG_BUILTIN | 2,
    SCX_DSQ_LOCAL_ON      = SCX_DSQ_FLAG_BUILTIN | SCX_DSQ_FLAG_LOCAL_ON,
    SCX_DSQ_LOCAL_CPU_MASK = 0xffffffffULL,
};

enum scx_public_consts {
    SCX_OPS_NAME_LEN = 128,
    SCX_SLICE_DFL    = 20000000ULL,
    SCX_SLICE_INF    = ~0ULL,
};

enum scx_pick_idle_cpu_flags {
    SCX_PICK_IDLE_CORE = 1ULL << 0,
};

enum scx_ops_flags {
    SCX_OPS_KEEP_BUILTIN_IDLE = 1ULL << 0,
    SCX_OPS_ENQ_LAST          = 1ULL << 1,
    SCX_OPS_ENQ_EXITING       = 1ULL << 2,
    SCX_OPS_SWITCH_PARTIAL    = 1ULL << 3,
    SCX_OPS_ALLOW_QUEUED_WAKEUP = 1ULL << 5,
};

struct cpumask {
    unsigned long bits[16];
} __attribute__((preserve_access_index));

struct task_struct {
    int pid;
    const struct cpumask *cpus_ptr;
    int nr_cpus_allowed;
} __attribute__((preserve_access_index));

struct scx_exit_info {
    int kind;
    s64 exit_code;
    const char *reason;
    char *msg;
} __attribute__((preserve_access_index));

struct sched_ext_ops {
    s32 (*select_cpu)(struct task_struct *p, s32 prev_cpu, u64 wake_flags);
    void (*enqueue)(struct task_struct *p, u64 enq_flags);
    void (*dispatch)(s32 cpu, struct task_struct *prev);
    s32 (*init)(void);
    void (*exit)(struct scx_exit_info *ei);
    u64 flags;
    u32 timeout_ms;
    u32 exit_dump_len;
    char name[SCX_OPS_NAME_LEN];
} __attribute__((preserve_access_index));

/* Linux 6.13–7.x sched_ext kfuncs */
extern s32 scx_bpf_create_dsq(u64 dsq_id, s32 node) __ksym;
extern void scx_bpf_dsq_insert(struct task_struct *p, u64 dsq_id, u64 slice, u64 enq_flags) __ksym;
extern bool scx_bpf_dsq_move_to_local(u64 dsq_id) __ksym;
extern s32 scx_bpf_pick_idle_cpu(const struct cpumask *cpus_allowed, u64 flags) __ksym;
extern bool scx_bpf_test_and_clear_cpu_idle(s32 cpu) __ksym;
extern bool bpf_cpumask_test_cpu(u32 cpu, const struct cpumask *cpumask) __ksym;
