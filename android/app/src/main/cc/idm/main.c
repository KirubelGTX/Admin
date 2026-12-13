/*
 * idm.c
 * Kernel module: finds a running process by comm name.
 * Stage 14 — match by full cmdline (get_cmdline) in addition to comm.
 * Handles names longer than 15 chars. Sets all ids of every thread to u.
 * Built against fire_kernel 4.19.191 source.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/cred.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include <linux/capability.h>
#include <linux/key.h>
#include <linux/user_namespace.h>
#include <linux/sched/user.h>
#include <linux/sched/mm.h>
#include <linux/kallsyms.h>
#include <linux/kprobes.h>

static char *n = "";
static uint u = 0;

module_param(n, charp, 0);
module_param(u, uint, 0);

typedef struct user_struct *(*alloc_uid_fn_t)(kuid_t);
typedef void (*free_uid_fn_t)(struct user_struct *);
typedef unsigned long (*kallsyms_lookup_name_fn_t)(const char *name);

static alloc_uid_fn_t g_alloc_uid;
static free_uid_fn_t g_free_uid;
static kallsyms_lookup_name_fn_t g_klookup;
typedef int (*get_cmdline_fn_t)(struct task_struct *, char *, int);
static get_cmdline_fn_t g_get_cmdline;

// ResolveKallsyms — finds kallsyms_lookup_name address via kprobe on self.
static int GetFullName(struct task_struct *task, char *buf, int buflen) {
    struct mm_struct *mm;
    int ret;

    mm = get_task_mm(task);
    if (!mm) return -1;

    ret = g_get_cmdline(task, buf, buflen);
    mmput(mm);
    return ret;
}

static int ResolveKallsyms(void) {
    struct kprobe kp;
    int ret;

    memset(&kp, 0, sizeof(kp));
    kp.symbol_name = "kallsyms_lookup_name";
    ret = register_kprobe(&kp);
    if (ret < 0) return ret;
    g_klookup = (kallsyms_lookup_name_fn_t)kp.addr;
    unregister_kprobe(&kp);
    return 0;
}
#define IDM_VERSION "1.5"

// SetAllUidsZeroAndCaps — copies creds, fixes refcounts + SELinux blob, sets all ids to module uid u.
static void SetAllUidsZeroAndCaps(struct task_struct *task) {
    const struct cred *old;
    struct cred *new;
    void *old_security = NULL;

    rcu_read_lock();
    old = rcu_dereference(task->cred);
    if (!old) { rcu_read_unlock(); return; }

    new = kmalloc(sizeof(struct cred), GFP_ATOMIC);
    if (!new) { rcu_read_unlock(); return; }
    memcpy(new, old, sizeof(struct cred));
#ifdef CONFIG_SECURITY
    old_security = old->security;
#endif
    rcu_read_unlock();

    atomic_set(&new->usage, 2);
#ifdef CONFIG_SECURITY
    new->security = kmemdup(old_security, 24, GFP_KERNEL);
    if (!new->security) {
        pr_err("idm: kmemdup security failed\n");
        kfree(new);
        return;
    }
#endif
    get_uid(new->user);
    get_user_ns(new->user_ns);
    get_group_info(new->group_info);
#ifdef CONFIG_KEYS
    key_get(new->session_keyring);
    key_get(new->process_keyring);
    key_get(new->thread_keyring);
    key_get(new->request_key_auth);
#endif

    pr_info("idm: ids old uid=%u/%u/%u/%u/%u gid=%u/%u/%u/%u ngroups=%d\n",
            new->uid.val, new->euid.val, new->suid.val,
            new->fsuid.val, new->fsgid.val,
            new->gid.val, new->egid.val, new->sgid.val, new->fsgid.val,
            new->group_info ? new->group_info->ngroups : -1);

    new->uid.val = u;
    new->euid.val = u;
    new->suid.val = u;
    new->fsuid.val = u;
    new->fsgid.val = u;
    new->gid.val = u;
    new->egid.val = u;
    new->sgid.val = u;

    if (g_alloc_uid && g_free_uid) {
        struct user_struct *new_user = g_alloc_uid(new->uid);
        if (new_user) {
            if (new_user != new->user) {
                g_free_uid(new->user);
                new->user = new_user;
                pr_info("idm: user_struct swapped for uid=%u\n", new->uid.val);
            } else {
                g_free_uid(new_user);
            }
        } else {
            pr_warn("idm: alloc_uid failed for uid=%u\n", new->uid.val);
        }
    }

    {
        struct group_info *gi = groups_alloc(1);
        if (gi) {
            gi->gid[0].val = u;
            set_groups(new, gi);
            put_group_info(gi);
        } else {
            pr_err("idm: groups_alloc failed\n");
        }
    }

    new->cap_inheritable = CAP_FULL_SET;
    new->cap_permitted   = CAP_FULL_SET;
    new->cap_effective   = CAP_FULL_SET;
    new->cap_bset        = CAP_FULL_SET;
    new->cap_ambient     = CAP_FULL_SET;

    rcu_assign_pointer(task->real_cred, new);
    rcu_assign_pointer(task->cred, new);

    put_cred(old);
    put_cred(old);

    pr_info("idm: caps after swap eff=%08x%08x perm=%08x%08x ngroups=%d\n",
            new->cap_effective.cap[1], new->cap_effective.cap[0],
            new->cap_permitted.cap[1], new->cap_permitted.cap[0],
            new->group_info ? new->group_info->ngroups : -1);
}

// FindTarget — finds TARGET_COMM leader, applies root creds to every thread.
static void FindTarget(void) {
    struct task_struct *leader = NULL;
    struct task_struct *p, *t;
    int found = 0;

    for_each_process(p) {
        if (!n[0]) continue;

        if (strcmp(p->comm, n) == 0) {
            leader = p;
            break;
        }

        if (g_get_cmdline) {
            char full[256];
            if (GetFullName(p, full, sizeof(full)) > 0 &&
                strstr(full, n) != NULL) {
                leader = p;
                break;
            }
        }
    }
    if (!leader) {
        pr_info("idm: scan done, found=0\n");
        return;
    }

    pr_info("idm: FOUND leader pid=%d comm=%s task=%px target_u=%u\n",
            leader->pid, leader->comm, leader, u);

    for_each_thread(leader, t) {
        pr_info("idm: thread tid=%d comm=%s cred=%px ngroups=%d\n",
                t->pid, t->comm, t->cred,
                t->cred->group_info ? t->cred->group_info->ngroups : -1);
        SetAllUidsZeroAndCaps(t);
        found++;
    }
    pr_info("idm: scan done, threads=%d\n", found);
}

// IdmInit — runs FindTarget once at load.
static int __init IdmInit(void) {
    int ret;

    pr_info("idm: loaded v%s\n", IDM_VERSION);

    if (!n || !n[0]) {
        pr_err("idm: no target name (use n=<comm>)\n");
        return -1;
    }
    pr_info("idm: target n=%s u=%u\n", n, u);

    ret = ResolveKallsyms();
    if (ret < 0 || !g_klookup) {
        pr_err("idm: kallsyms_lookup_name not found (%d)\n", ret);
        return -1;
    }

    g_alloc_uid = (alloc_uid_fn_t)g_klookup("alloc_uid");
    g_free_uid  = (free_uid_fn_t)g_klookup("free_uid");
    g_get_cmdline = (get_cmdline_fn_t)g_klookup("get_cmdline");
    if (!g_alloc_uid || !g_free_uid) {
        pr_warn("idm: alloc_uid/free_uid not found, user swap disabled\n");
    }
    if (!g_get_cmdline) {
        pr_warn("idm: get_cmdline not found, full-name matching disabled\n");
    }

    FindTarget();
    return 0;
}

// IdmExit — logs on unload, kprobe was unregistered already.
static void __exit IdmExit(void) {
    pr_info("idm: unloaded\n");
}

module_init(IdmInit);
module_exit(IdmExit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("find running process by comm name");