// ProcTracker/Main.c — hooks fork/exec/exit; feeds events via /proc/pp.
// Readers block on read() until an event arrives, then re-block after each.
// Only emits for group leaders (fork) and last-live-thread (exit).
// calls: kprobe wake_up_new_task, kretprobe __arm64_sys_execve(+at), kprobe kill_orphaned_pgrp.
//
// /proc/pp line format: "<TYPE> <pid> <comm>\n" where TYPE is N=NEW, X=EXEC, E=EXIT.
// Multiple readers OK. Slow readers silently skip missed events (ring is 256 deep).
// Kernel never closes a reader's fd — only the reader's own close() ends it.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/proc_fs.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/wait.h>
#include <linux/spinlock.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/ptrace.h>

#define PP_RING_SIZE 256
#define PP_COMM_LEN 16
#define PP_BUF_LEN 40

struct pp_event {
    char type;
    pid_t pid;
    char comm[PP_COMM_LEN];
};

struct pp_reader {
    u64 pos;
};

static struct pp_event pp_ring[PP_RING_SIZE];
static u64 pp_total;
static DEFINE_SPINLOCK(pp_lock);
static DECLARE_WAIT_QUEUE_HEAD(pp_wait);
static struct proc_dir_entry *pp_entry;

// function:pp_emit — locks ring, appends one event, wakes all blocked readers.
static void pp_emit(char type, pid_t pid, const char *comm) {
    unsigned long flags;
    struct pp_event *e;
    spin_lock_irqsave(&pp_lock, flags);
    e = &pp_ring[pp_total % PP_RING_SIZE];
    e->type = type;
    e->pid = pid;
    strncpy(e->comm, comm, PP_COMM_LEN - 1);
    e->comm[PP_COMM_LEN - 1] = 0;
    pp_total++;
    spin_unlock_irqrestore(&pp_lock, flags);
    wake_up_interruptible(&pp_wait);
}

// function:pp_new_pre — kprobe on wake_up_new_task, emits NEW only for group leaders. calls: pp_emit.
static int pp_new_pre(struct kprobe *kp, struct pt_regs *regs) {
    struct task_struct *task = (struct task_struct *)regs->regs[0];
    if (!task || task->pid != task->tgid) return 0;
    pp_emit('N', task->pid, task->comm);
    return 0;
}

// function:pp_exit_pre — kprobe on kill_orphaned_pgrp, emits EXIT once per process. calls: pp_emit.
static int pp_exit_pre(struct kprobe *kp, struct pt_regs *regs) {
    struct task_struct *tsk = (struct task_struct *)regs->regs[0];
    if (!tsk) return 0;
    if (tsk->nsproxy) return 0;
    pp_emit('E', tsk->pid, tsk->comm);
    return 0;
}

// function:pp_exec_ret — kretprobe return on exec syscall wrappers, emits EXEC on success. calls: pp_emit.
static int pp_exec_ret(struct kretprobe_instance *ri, struct pt_regs *regs) {
    if (regs_return_value(regs) != 0) return 0;
    pp_emit('X', current->pid, current->comm);
    return 0;
}

static struct kprobe kp_new = {
    .symbol_name = "wake_up_new_task",
    .pre_handler = pp_new_pre,
};

static struct kprobe kp_exit = {
    .symbol_name = "kill_orphaned_pgrp",
    .pre_handler = pp_exit_pre,
};

static struct kretprobe kr_exec = {
    .kp.symbol_name = "__arm64_sys_execve",
    .handler = pp_exec_ret,
    .maxactive = 64,
};

static struct kretprobe kr_execat = {
    .kp.symbol_name = "__arm64_sys_execveat",
    .handler = pp_exec_ret,
    .maxactive = 64,
};

// function:pp_open — allocates per-reader state, starts at current total. calls: kmalloc.
static int pp_open(struct inode *inode, struct file *file) {
    struct pp_reader *r = kmalloc(sizeof(*r), GFP_KERNEL);
    unsigned long flags;
    if (!r) return -ENOMEM;
    spin_lock_irqsave(&pp_lock, flags);
    r->pos = pp_total;
    spin_unlock_irqrestore(&pp_lock, flags);
    file->private_data = r;
    return 0;
}

// function:pp_release — frees per-reader state. calls: kfree.
static int pp_release(struct inode *inode, struct file *file) {
    kfree(file->private_data);
    return 0;
}

// function:pp_has_data — returns nonzero if reader has an event pending.
static int pp_has_data(struct pp_reader *r) {
    unsigned long flags;
    int ret;
    spin_lock_irqsave(&pp_lock, flags);
    ret = (r->pos != pp_total);
    spin_unlock_irqrestore(&pp_lock, flags);
    return ret;
}

// function:pp_read — blocks until next event, copies one line to user. calls: wait_event_interruptible, snprintf, copy_to_user.
static ssize_t pp_read(struct file *file, char __user *buf, size_t len, loff_t *off) {
    struct pp_reader *r = file->private_data;
    struct pp_event e;
    unsigned long flags;
    char out[PP_BUF_LEN];
    int n, ret;

    if (len < PP_BUF_LEN) return -EINVAL;

    ret = wait_event_interruptible(pp_wait, pp_has_data(r));
    if (ret) return ret;

    spin_lock_irqsave(&pp_lock, flags);
    if (pp_total - r->pos > PP_RING_SIZE)
        r->pos = pp_total - PP_RING_SIZE;
    e = pp_ring[r->pos % PP_RING_SIZE];
    r->pos++;
    spin_unlock_irqrestore(&pp_lock, flags);

    n = snprintf(out, PP_BUF_LEN, "%c %d %s\n", e.type, e.pid, e.comm);
    if (copy_to_user(buf, out, n)) return -EFAULT;
    return n;
}

static const struct file_operations pp_fops = {
    .owner = THIS_MODULE,
    .open = pp_open,
    .read = pp_read,
    .release = pp_release,
};

// function:ProcTracker_init — registers hooks + creates /proc/pp. calls: register_kprobe, register_kretprobe, proc_create.
static int __init ProcTracker_init(void) {
    int ret;
    ret = register_kprobe(&kp_new);
    if (ret) pr_err("ProcTracker: wake_up_new_task hook failed %d\n", ret);
    ret = register_kprobe(&kp_exit);
    if (ret) pr_err("ProcTracker: kill_orphaned_pgrp hook failed %d\n", ret);
    ret = register_kretprobe(&kr_exec);
    if (ret) pr_err("ProcTracker: __arm64_sys_execve hook failed %d\n", ret);

    ret = register_kretprobe(&kr_execat);
    if (ret) pr_err("ProcTracker: __arm64_sys_execveat hook failed %d\n", ret);
    pp_entry = proc_create("pp", 0666, NULL, &pp_fops);
    if (!pp_entry) return -ENOMEM;
    pr_info("ProcTracker: loaded\n");
    return 0;
}

// function:ProcTracker_exit — unregisters hooks, removes /proc/pp. calls: unregister_kprobe, unregister_kretprobe, remove_proc_entry.
static void __exit ProcTracker_exit(void) {
    remove_proc_entry("pp", NULL);
    unregister_kretprobe(&kr_exec);
    unregister_kretprobe(&kr_execat);
    unregister_kprobe(&kp_exit);
    unregister_kprobe(&kp_new);
    pr_info("ProcTracker: unloaded\n");
}

module_init(ProcTracker_init);
module_exit(ProcTracker_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Admin");
MODULE_DESCRIPTION("Process tracker: /proc/pp feeds new/exec/exit events to readers");