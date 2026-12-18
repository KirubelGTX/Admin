// BandLock.c — kernel module that blocks 5GHz (or 2.4GHz) Wi-Fi connects at
// the driver level, bypassing wpa_supplicant AND the Android framework.
// Kprobes mtk_cfg80211_connect in wlan_drv_gen4m. Reads sme->channel->center_freq
// inside the pre_handler; if the freq falls in the blocked band, forces -EINVAL
// and skips the function so cfg80211 sees a failed connect.
// /proc/bandlock toggle: 0 = free, 1 = block 5GHz (2.4 only), 2 = block 2.4GHz (5 only).
// Built against FireKernel 4.19.191 for MT6768. Same pattern as FrameBlocker.ko.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/errno.h>
#include <linux/string.h>

#define PROC_NAME      "bandlock"
#define TARGET_SYMBOL  "cfg80211_inform_bss_frame_data"
#define CHANNEL_OFFSET 0
#define FREQ_OFFSET    4
#define FREQ_SIZE      2
#define FREQ_24_MIN    2400
#define FREQ_24_MAX    2500
#define FREQ_5_MIN     4900
#define FREQ_5_MAX     5900

static struct kprobe g_kp;
static struct kprobe g_kp_getbss;
static struct kprobe g_kp_expire;
static struct kprobe g_kp_roam;
static struct kprobe g_kp_btm;
static struct kprobe g_kp_discon;
static bool g_getbss_armed = false;
static bool g_roam_armed = false;
static bool g_btm_armed = false;
static bool g_discon_armed = false;
static void *g_rdev = NULL;
static void (*g_bss_age)(void *rdev, unsigned long age_secs) = NULL;
static void (*g_bss_expire)(void *rdev) = NULL;
static struct proc_dir_entry *g_proc;
static int g_mode = 0;
static unsigned long g_hits = 0;
static unsigned long g_blocks = 0;

// function:read_center_freq — safely reads sme->channel->center_freq, 0 on any failure. calls: probe_kernel_read.
static u16 read_center_freq(unsigned long sme_ptr) {
    unsigned long chan_ptr = 0;
    u16 freq = 0;
    if (!sme_ptr) { pr_info("BandLock: sme=NULL\n"); return 0; }
    if (probe_kernel_read(&chan_ptr, (void *)(sme_ptr + CHANNEL_OFFSET), sizeof(chan_ptr)) != 0) { pr_info("BandLock: read chan_ptr fail\n"); return 0; }
    if (!chan_ptr) { pr_info("BandLock: chan=NULL\n"); return 0; }
    if (probe_kernel_read(&freq, (void *)(chan_ptr + FREQ_OFFSET), FREQ_SIZE) != 0) { pr_info("BandLock: read freq fail\n"); return 0; }
    pr_info("BandLock: freq=%u sme=%px chan=%px\n", freq, (void *)sme_ptr, (void *)chan_ptr);
    return freq;
}

// function:block_bss — pre_handler on cfg80211_inform_bss_frame_data, drops unwanted band. calls: read_center_freq.
static int block_bss(struct kprobe *p, struct pt_regs *regs) {
    u16 freq;
    if (g_mode == 0) return 0;
    g_hits++;
    freq = read_center_freq((unsigned long)regs->regs[1]);
    if (freq == 0) return 0;
    if (g_mode == 1 && freq >= FREQ_5_MIN && freq <= FREQ_5_MAX) {
        regs->regs[0] = 0;
        regs->pc = regs->regs[30];
        g_blocks++;
        return 1;
    }
    if (g_mode == 2 && freq >= FREQ_24_MIN && freq <= FREQ_24_MAX) {
        regs->regs[0] = 0;
        regs->pc = regs->regs[30];
        g_blocks++;
        return 1;
    }
    return 0;
}

// function:capture_rdev — pre_handler on cfg80211_bss_expire, saves rdev once. calls: nothing.
static int capture_rdev(struct kprobe *p, struct pt_regs *regs) {
    if (!g_rdev) {
        g_rdev = (void *)regs->regs[0];
        pr_info("BandLock: captured rdev=%px\n", g_rdev);
    }
    return 0;
}

// function:flush_bss_cache — ages every cached BSS to ancient then expires them,
// killing stale blocked-band entries. calls: g_bss_age, g_bss_expire.
static void flush_bss_cache(void) {
    if (!g_rdev || !g_bss_age || !g_bss_expire) {
        pr_info("BandLock: flush skipped (rdev=%px age=%px exp=%px)\n",
                g_rdev, g_bss_age, g_bss_expire);
        return;
    }
    g_bss_age(g_rdev, 999999);
    g_bss_expire(g_rdev);
    pr_info("BandLock: flushed BSS cache\n");
}

// function:read_chan_freq — reads center_freq from a bare ieee80211_channel*, 0 on fail. calls: probe_kernel_read.
static u16 read_chan_freq(unsigned long chan_ptr) {
    u16 freq = 0;
    if (!chan_ptr) return 0;
    if (probe_kernel_read(&freq, (void *)(chan_ptr + FREQ_OFFSET), FREQ_SIZE) != 0) return 0;
    return freq;
}

// function:block_roam — pre_handler on roamingFsmRunEventStart. In any locked mode
// (1 or 2), skips the function so the roam state machine never fires. Initial
// connect uses saaFsm (different FSM), so it's untouched. calls: nothing.
static int block_roam(struct kprobe *p, struct pt_regs *regs) {
    if (g_mode == 0) return 0;
    g_blocks++;
    regs->pc = regs->regs[30];
    return 1;
}

// function:block_getbss — pre_handler on cfg80211_get_bss. If a blocked-band channel is
// being looked up, returns NULL so the driver can't fetch the stale cached BSS. calls: read_chan_freq.
static int block_getbss(struct kprobe *p, struct pt_regs *regs) {
    u16 freq;
    if (g_mode == 0) return 0;
    freq = read_chan_freq((unsigned long)regs->regs[1]);
    if (freq == 0) return 0;
    if (g_mode == 1 && freq >= FREQ_5_MIN && freq <= FREQ_5_MAX) {
        regs->regs[0] = 0;
        regs->pc = regs->regs[30];
        g_blocks++;
        return 1;
    }
    if (g_mode == 2 && freq >= FREQ_24_MIN && freq <= FREQ_24_MAX) {
        regs->regs[0] = 0;
        regs->pc = regs->regs[30];
        g_blocks++;
        return 1;
    }
    return 0;
}

// function:proc_read — reports mode + hit/block counters. calls: snprintf, copy_to_user.
static ssize_t proc_read(struct file *file, char __user *ubuf, size_t count, loff_t *ppos) {
    char buf[128];
    int len;
    if (*ppos > 0) return 0;
    len = snprintf(buf, sizeof(buf), "mode=%d hits=%lu blocks=%lu\n", g_mode, g_hits, g_blocks);
    if (len < 0) return -EIO;
    if ((size_t)len > count) len = count;
    if (copy_to_user(ubuf, buf, len)) return -EFAULT;
    *ppos += len;
    return len;
}

// function:proc_write — parses one digit, sets mode. calls: copy_from_user.
static ssize_t proc_write(struct file *file, const char __user *ubuf, size_t count, loff_t *ppos) {
    char buf[8];
    if (count == 0 || count >= sizeof(buf)) return -EINVAL;
    if (copy_from_user(buf, ubuf, count)) return -EFAULT;
    buf[count] = '\0';
    if (buf[0] < '0' || buf[0] > '2') return -EINVAL;
    {
        int new_mode = buf[0] - '0';
        if (new_mode != g_mode) {
            g_mode = new_mode;
            flush_bss_cache();
        }
    }
    pr_info("BandLock: mode=%d\n", g_mode);
    return count;
}

static const struct file_operations g_fops = {
    .owner = THIS_MODULE,
    .read  = proc_read,
    .write = proc_write,
};

// function:BandLock_init — registers kprobe + proc entry. calls: register_kprobe, proc_create.
static int __init BandLock_init(void) {
    int ret;
    {
        struct kprobe tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.symbol_name = "kallsyms_lookup_name";
        if (register_kprobe(&tmp) == 0) {
            unsigned long (*kln)(const char *) = (unsigned long (*)(const char *))tmp.addr;
            unregister_kprobe(&tmp);
            g_bss_age = (void (*)(void *, unsigned long))kln("cfg80211_bss_age");
            g_bss_expire = (void (*)(void *))kln("cfg80211_bss_expire");
            pr_info("BandLock: bss_age=%px bss_expire=%px\n", g_bss_age, g_bss_expire);
        }
    }
    g_kp.symbol_name = TARGET_SYMBOL;
    g_kp.pre_handler = block_bss;
    ret = register_kprobe(&g_kp);
    if (ret < 0) {
        pr_err("BandLock: register_kprobe(%s) failed: %d\n", TARGET_SYMBOL, ret);
        return ret;
    }
    pr_info("BandLock: kprobe armed on %s at %px\n", TARGET_SYMBOL, g_kp.addr);
    g_kp_expire.symbol_name = "cfg80211_bss_expire";
    g_kp_expire.pre_handler = capture_rdev;
    if (register_kprobe(&g_kp_expire) < 0) {
        pr_warn("BandLock: register_kprobe(cfg80211_bss_expire) failed\n");
    } else {
        pr_info("BandLock: kprobe armed on cfg80211_bss_expire\n");
    }
    g_kp_roam.symbol_name = "roamingFsmRunEventStart";
    g_kp_roam.pre_handler = block_roam;
    if (register_kprobe(&g_kp_roam) < 0) {
        pr_warn("BandLock: register_kprobe(roamingFsmRunEventStart) failed\n");
    } else {
        pr_info("BandLock: kprobe armed on roamingFsmRunEventStart\n");
        g_roam_armed = true;
    }
    g_kp_btm.symbol_name = "aisFsmRunEventBssTransition";
    g_kp_btm.pre_handler = block_roam;
    if (register_kprobe(&g_kp_btm) < 0) {
        pr_warn("BandLock: register_kprobe(aisFsmRunEventBssTransition) failed\n");
    } else {
        pr_info("BandLock: kprobe armed on aisFsmRunEventBssTransition\n");
        g_btm_armed = true;
    }
    g_kp_discon.symbol_name = "aisFsmRoamingDisconnectPrevAP";
    g_kp_discon.pre_handler = block_roam;
    if (register_kprobe(&g_kp_discon) < 0) {
        pr_warn("BandLock: register_kprobe(aisFsmRoamingDisconnectPrevAP) failed\n");
    } else {
        pr_info("BandLock: kprobe armed on aisFsmRoamingDisconnectPrevAP\n");
        g_discon_armed = true;
    }
    g_kp_getbss.symbol_name = "cfg80211_get_bss";
    g_kp_getbss.pre_handler = block_getbss;
    ret = register_kprobe(&g_kp_getbss);
    if (ret < 0) {
        pr_warn("BandLock: register_kprobe(cfg80211_get_bss) failed: %d\n", ret);
    } else {
        pr_info("BandLock: kprobe armed on cfg80211_get_bss at %px\n", g_kp_getbss.addr);
        g_getbss_armed = true;
    }
    g_proc = proc_create(PROC_NAME, 0666, NULL, &g_fops);
    if (!g_proc) {
        pr_err("BandLock: proc_create failed\n");
        unregister_kprobe(&g_kp);
        return -ENOMEM;
    }
    pr_info("BandLock: /proc/%s ready\n", PROC_NAME);
    return 0;
}

// function:BandLock_exit — removes proc, unregisters kprobe. calls: remove_proc_entry, unregister_kprobe.
static void __exit BandLock_exit(void) {
    if (g_proc) remove_proc_entry(PROC_NAME, NULL);
    unregister_kprobe(&g_kp);
    if (g_getbss_armed) unregister_kprobe(&g_kp_getbss);
    unregister_kprobe(&g_kp_expire);
    if (g_roam_armed) unregister_kprobe(&g_kp_roam);
    if (g_btm_armed) unregister_kprobe(&g_kp_btm);
    if (g_discon_armed) unregister_kprobe(&g_kp_discon);
    pr_info("BandLock: unloaded (hits=%lu blocks=%lu)\n", g_hits, g_blocks);
}

module_init(BandLock_init);
module_exit(BandLock_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("blocks 5GHz or 2.4GHz Wi-Fi connects at the driver level");