// NetBlocker.c — kernel module that drops traffic for blocked UIDs.
// Hook OUT (v4+v6): reads skb->sk->sk_uid, drops on list match (working).
// Hook IN  (v4+v6): stub, always ACCEPT (5-tuple lookup comes later).
// /proc/nb: read = one blocked UID per line, write "block <uid>" / "unblock <uid>".
// Built against fire_kernel 4.19.191 source tree.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/netfilter.h>
#include <linux/netfilter_ipv4.h>
#include <linux/netfilter_ipv6.h>
#include <linux/skbuff.h>
#include <linux/socket.h>
#include <net/sock.h>
#include <linux/uidgid.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <net/net_namespace.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/atomic.h>
#include <linux/kprobes.h>
#include <linux/kallsyms.h>

struct blocked_uid {
    struct list_head node;
    kuid_t uid;
};

static LIST_HEAD(g_blocked);
static DEFINE_SPINLOCK(g_lock);

static struct nf_hook_ops g_out4_ops;

// g_klookup — function pointer to kallsyms_lookup_name for resolving symbols.
typedef unsigned long (*kallsyms_lookup_name_t)(const char *name);
static kallsyms_lookup_name_t g_klookup = NULL;

// g_kp — our kprobe on sk_filter_trim_cap for blocking incoming packets.
static struct kprobe g_kp;
static struct nf_hook_ops g_out6_ops;
static struct nf_hook_ops g_in4_ops;
static struct nf_hook_ops g_in6_ops;
static struct proc_dir_entry *g_proc;
static atomic_t g_out_drops = ATOMIC_INIT(0);
static atomic_t g_in_drops = ATOMIC_INIT(0);

// function:is_blocked_uid — spin-locked list scan, true if uid matches a blocked entry. calls: nothing.
static bool is_blocked_uid(u32 uid) {
    struct blocked_uid *b;
    unsigned long flags;
    bool hit = false;
    spin_lock_irqsave(&g_lock, flags);
    list_for_each_entry(b, &g_blocked, node) {
        if (b->uid.val == uid) { hit = true; break; }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return hit;
}

// function:hook_out — LOCAL_OUT hook (v4+v6 share), drops skb when sk_uid is blocked. calls: is_blocked_uid.
static unsigned int hook_out(void *priv, struct sk_buff *skb, const struct nf_hook_state *state) {
    struct sock *sk = skb->sk;
    if (sk && is_blocked_uid(sk->sk_uid.val)) {
        atomic_inc(&g_out_drops);
        return NF_DROP;
    }
    return NF_ACCEPT;
}

// function:sk_filter_pre_handler — kprobe pre_handler for sk_filter_trim_cap, drops incoming packets for blocked UIDs by forcing an -EPERM return. calls: is_blocked_uid.
static int sk_filter_pre_handler(struct kprobe *p, struct pt_regs *regs) {
    struct sock *sk = (struct sock *)(regs->regs[0]);
    if (sk && is_blocked_uid(sk->sk_uid.val)) {
        atomic_inc(&g_in_drops);
        regs->regs[0] = (unsigned long)(-EPERM);
        regs->pc = regs->regs[30];
        return 1;
    }
    return 0;
}
static unsigned int hook_in(void *priv, struct sk_buff *skb, const struct nf_hook_state *state) {
    return NF_ACCEPT;
}

// function:proc_read — dumps every blocked UID one per line, capped at 4KB. calls: kmalloc, snprintf, copy_to_user, kfree.
static ssize_t proc_read(struct file *file, char __user *ubuf, size_t count, loff_t *ppos) {
    char *buf;
    size_t bufsize = 4096;
    size_t off = 0;
    struct blocked_uid *b;
    unsigned long flags;

    if (*ppos > 0) return 0;
    buf = kmalloc(bufsize, GFP_KERNEL);
    if (!buf) return -ENOMEM;

    spin_lock_irqsave(&g_lock, flags);
    list_for_each_entry(b, &g_blocked, node) {
        if (off >= bufsize - 16) break;
        off += snprintf(buf + off, bufsize - off, "%u\n", b->uid.val);
    }
    spin_unlock_irqrestore(&g_lock, flags);

    if (off > count) off = count;
    if (copy_to_user(ubuf, buf, off)) { kfree(buf); return -EFAULT; }
    kfree(buf);
    *ppos += off;
    return off;
}

// function:proc_write — accepts "block <uid>" / "unblock <uid>", updates list under spinlock. calls: copy_from_user, sscanf, kmalloc, kfree.
static ssize_t proc_write(struct file *file, const char __user *ubuf, size_t count, loff_t *ppos) {
    char buf[64];
    char cmd[16];
    u32 uid;
    int n;
    struct blocked_uid *b;
    struct blocked_uid *tmp;
    unsigned long flags;

    if (count == 0 || count >= sizeof(buf)) return -EINVAL;
    if (copy_from_user(buf, ubuf, count)) return -EFAULT;
    buf[count] = '\0';

    n = sscanf(buf, "%15s %u", cmd, &uid);
    if (n != 2) return -EINVAL;

    if (strcmp(cmd, "block") == 0) {
        bool exists = false;
        spin_lock_irqsave(&g_lock, flags);
        list_for_each_entry(b, &g_blocked, node) {
            if (b->uid.val == uid) { exists = true; break; }
        }
        spin_unlock_irqrestore(&g_lock, flags);
        if (exists) return count;

        b = kmalloc(sizeof(*b), GFP_KERNEL);
        if (!b) return -ENOMEM;
        b->uid = KUIDT_INIT(uid);
        spin_lock_irqsave(&g_lock, flags);
        list_add_tail(&b->node, &g_blocked);
        spin_unlock_irqrestore(&g_lock, flags);
        pr_info("netblocker: blocked uid=%u\n", uid);
        return count;
    }

    if (strcmp(cmd, "unblock") == 0) {
        spin_lock_irqsave(&g_lock, flags);
        list_for_each_entry_safe(b, tmp, &g_blocked, node) {
            if (b->uid.val == uid) {
                list_del(&b->node);
                spin_unlock_irqrestore(&g_lock, flags);
                kfree(b);
                pr_info("netblocker: unblocked uid=%u\n", uid);
                return count;
            }
        }
        spin_unlock_irqrestore(&g_lock, flags);
        return count;
    }

    return -EINVAL;
}

static const struct file_operations g_fops = {
    .owner = THIS_MODULE,
    .read  = proc_read,
    .write = proc_write,
};

// function:NetBlockerInit — registers OUT(v4/v6)+IN(v4/v6) hooks on init_net, creates /proc/nb. calls: nf_register_net_hook, proc_create.
static int __init NetBlockerInit(void) {
    int ret;

    g_out4_ops.hook = hook_out;
    g_out4_ops.pf = PF_INET;
    g_out4_ops.hooknum = NF_INET_LOCAL_OUT;
    g_out4_ops.priority = NF_IP_PRI_FIRST;
    ret = nf_register_net_hook(&init_net, &g_out4_ops);
    if (ret < 0) { pr_info("netblocker: OUT4 register failed (%d)\n", ret); return ret; }

    g_out6_ops.hook = hook_out;
    g_out6_ops.pf = PF_INET6;
    g_out6_ops.hooknum = NF_INET_LOCAL_OUT;
    g_out6_ops.priority = NF_IP_PRI_FIRST;
    ret = nf_register_net_hook(&init_net, &g_out6_ops);
    if (ret < 0) { pr_info("netblocker: OUT6 register failed (%d)\n", ret); goto fail_out4; }

    g_in4_ops.hook = hook_in;
    g_in4_ops.pf = PF_INET;
    g_in4_ops.hooknum = NF_INET_LOCAL_IN;
    g_in4_ops.priority = NF_IP_PRI_FIRST;
    ret = nf_register_net_hook(&init_net, &g_in4_ops);
    if (ret < 0) { pr_info("netblocker: IN4 register failed (%d)\n", ret); goto fail_out6; }

    g_in6_ops.hook = hook_in;
    g_in6_ops.pf = PF_INET6;
    g_in6_ops.hooknum = NF_INET_LOCAL_IN;
    g_in6_ops.priority = NF_IP_PRI_FIRST;
    ret = nf_register_net_hook(&init_net, &g_in6_ops);
    if (ret < 0) { pr_info("netblocker: IN6 register failed (%d)\n", ret); goto fail_in4; }

    // Resolve kallsyms_lookup_name using a temporary kprobe
    {
        struct kprobe kp = { .symbol_name = "kallsyms_lookup_name" };
        if (register_kprobe(&kp) < 0) {
            pr_info("netblocker: kallsyms_lookup_name not found\n");
            ret = -ENOENT;
            goto fail_in6;
        }
        g_klookup = (kallsyms_lookup_name_t)kp.addr;
        unregister_kprobe(&kp);
    }

    // Register the kprobe on sk_filter_trim_cap
    g_kp.symbol_name = "sk_filter_trim_cap";
    g_kp.pre_handler = sk_filter_pre_handler;
    ret = register_kprobe(&g_kp);
    if (ret < 0) {
        pr_info("netblocker: sk_filter_trim_cap kprobe failed (%d)\n", ret);
        goto fail_in6;
    }

    g_proc = proc_create("nb", 0666, NULL, &g_fops);
    if (!g_proc) {
        pr_info("netblocker: proc_create failed\n");
        ret = -ENOMEM;
        goto fail_kp;
    }

    pr_info("netblocker: loaded, /proc/nb ready, kprobe armed\n");
    return 0;

fail_kp:
    unregister_kprobe(&g_kp);
fail_in6:
    nf_unregister_net_hook(&init_net, &g_in6_ops);
fail_in4:
    nf_unregister_net_hook(&init_net, &g_in4_ops);
fail_out6:
    nf_unregister_net_hook(&init_net, &g_out6_ops);
fail_out4:
    nf_unregister_net_hook(&init_net, &g_out4_ops);
    return ret;
}

// function:NetBlockerExit — unregisters all 4 hooks, removes /proc entry. calls: nf_unregister_net_hook, remove_proc_entry.
static void __exit NetBlockerExit(void) {
    nf_unregister_net_hook(&init_net, &g_out4_ops);
    nf_unregister_net_hook(&init_net, &g_out6_ops);
    nf_unregister_net_hook(&init_net, &g_in4_ops);
    nf_unregister_net_hook(&init_net, &g_in6_ops);
    unregister_kprobe(&g_kp);
    if (g_proc) remove_proc_entry("nb", NULL);
    pr_info("netblocker: unloaded, out_drops=%d in_drops=%d\n",
            atomic_read(&g_out_drops), atomic_read(&g_in_drops));
}

module_init(NetBlockerInit);
module_exit(NetBlockerExit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("drops traffic for blocked UIDs, managed via /proc/nb");