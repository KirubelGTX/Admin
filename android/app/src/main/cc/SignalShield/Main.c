/*
 * SignalShield — kernel module: silently drops ALL signals sent to a
 * target process (matched by comm or cmdline, like idm).
 * Hook point: do_send_sig_info. Sender gets fake success, target never sees.
 * Built against fire_kernel 4.19.191 source (reference only, actual phone
 * kernel has same SOC but different build).
 */

#define SIGNALSHIELD_VERSION "v1.0.0"

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/kallsyms.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/sched/mm.h>

static char *n = "";
module_param(n, charp, 0);

// g_klookup — cached kallsyms_lookup_name fn ptr, resolved once at init.
typedef unsigned long (*kallsyms_lookup_name_fn_t)(const char *name);
static kallsyms_lookup_name_fn_t g_klookup;

// g_get_cmdline — cached get_cmdline fn ptr, resolved once at init.
// used to match targets whose comm is truncated at 15 chars.
typedef int (*get_cmdline_fn_t)(struct task_struct *, char *, int);
static get_cmdline_fn_t g_get_cmdline;

// g_target_tgid — cached tgid of the matched process. 0 = not found.
// all threads in that process share this tgid, so one int covers everyone.
static pid_t g_target_tgid;

// function:GetFullName — reads full cmdline of a task, returns bytes read or -1 if no mm. calls: get_task_mm, mmput.
static int GetFullName(struct task_struct *task, char *buf, int buflen) {
    struct mm_struct *mm;
    int ret;

    mm = get_task_mm(task);
    if (!mm) return -1;

    ret = g_get_cmdline(task, buf, buflen);
    mmput(mm);
    return ret;
}

// function:FindTarget — walks every process, matches n by comm OR cmdline, caches leader tgid. calls: GetFullName.
static void FindTarget(void) {
    struct task_struct *p;

    if (!n[0]) return;

    for_each_process(p) {
        if (strcmp(p->comm, n) == 0) {
            g_target_tgid = p->tgid;
            pr_info("signalshield: matched by comm, tgid=%d comm=%s\n",
                    g_target_tgid, p->comm);
            return;
        }
        if (g_get_cmdline) {
            char full[256];
            if (GetFullName(p, full, sizeof(full)) > 0 &&
                strstr(full, n) != NULL) {
                g_target_tgid = p->tgid;
                pr_info("signalshield: matched by cmdline, tgid=%d cmdline=%s\n",
                        g_target_tgid, full);
                return;
            }
        }
    }
    pr_info("signalshield: target '%s' not found\n", n);
}

// g_kp — kprobe on do_send_sig_info, our single hook point.
static struct kprobe g_kp;

// function:SignalShieldPre — kprobe pre_handler: if target tgid matches, fake return 0 and jump to LR. calls: nothing.
static int SignalShieldPre(struct kprobe *p, struct pt_regs *regs) {
    struct task_struct *t = (struct task_struct *)regs->regs[2];
    if (t && t->tgid == g_target_tgid) {
        regs->regs[0] = 0;          // fake success return value
        regs->pc = regs->regs[30];  // jump to LR, skip whole function
        return 1;                   // kprobe: handled, no single-step
    }
    return 0;                       // not our target, run normally
}

// function:ResolveKallsyms — finds kallsyms_lookup_name via kprobe on self. calls: register_kprobe, unregister_kprobe.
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

// function:SignalShieldInit — skeleton only, logs load + target name. calls: pr_info.
static int __init SignalShieldInit(void) {
    int ret;

    pr_info("signalshield: %s loaded, target n=%s\n", SIGNALSHIELD_VERSION, n);

    ret = ResolveKallsyms();
    if (ret < 0 || !g_klookup) {
        pr_err("signalshield: kallsyms_lookup_name not found (%d)\n", ret);
        return -1;
    }
    pr_info("signalshield: kallsyms_lookup_name resolved at %px\n", g_klookup);

    g_get_cmdline = (get_cmdline_fn_t)g_klookup("get_cmdline");
    if (!g_get_cmdline) {
        pr_warn("signalshield: get_cmdline not found, comm-only matching\n");
    }

    FindTarget();

    if (g_target_tgid == 0) {
        pr_warn("signalshield: target not found, no hook armed\n");
        return 0;
    }

    g_kp.symbol_name = "do_send_sig_info";
    g_kp.pre_handler = SignalShieldPre;
    ret = register_kprobe(&g_kp);
    if (ret < 0) {
        pr_err("signalshield: failed to arm kprobe on do_send_sig_info (%d)\n", ret);
        return ret;
    }
    pr_info("signalshield: kprobe armed on do_send_sig_info, tgid=%d\n", g_target_tgid);

    return 0;
}

// function:SignalShieldExit — unregisters the kprobe, logs unload. calls: unregister_kprobe, pr_info.
static void __exit SignalShieldExit(void) {
    if (g_kp.pre_handler) {
        unregister_kprobe(&g_kp);
        pr_info("signalshield: kprobe disarmed\n");
    }
    pr_info("signalshield: unloaded\n");
}

module_init(SignalShieldInit);
module_exit(SignalShieldExit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("silently drops signals to a target process");