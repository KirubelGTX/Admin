// FrameBlocker.c — freeze via composer ion_fd swap.
//
// ============================================================================
// PURPOSE
// ============================================================================
// TECNO KI7 (MT6768), Android 12, kernel 4.19.191, MTK legacy DDP display path.
// Freezes the on-screen frame so a userspace daemon (GlassSnap / PatternScreen
// in UIMD) can paint a custom overlay without composer HAL repainting over it.
// Modern Android equivalent would be a secure video layer; on this device the
// only path is intercepting composer's buffer submit and pointing it at ours.
//
// ============================================================================
// HOW IT WORKS
// ============================================================================
// Composer HAL (android.hardware.graphics.composer@2.1-service) drives the
// panel via ioctls on a MTK display device. Every frame it calls
// mtk_disp_mgr_ioctl with cmd 0x40244fcc = DISP_IOCTL_PREPARE_INPUT_BUFFER
// (ioctl encode: _IOW('O', 204, struct disp_buffer_info) — 36 bytes).
//
// disp_buffer_info layout (offset : field):
//   0  : session_id       (unsigned int)
//   4  : layer_id         (unsigned int)
//   8  : layer_en         (unsigned int)
//   12 : ion_fd           (int)            <-- we rewrite this
//   16 : cache_sync       (unsigned int)
//   20 : index            (unsigned int)   <-- returned by driver
//   24 : fence_fd         (int)
//   28 : interface_index  (unsigned int)
//   32 : interface_fence_fd (int)
//
// The kprobe fires on mtk_disp_mgr_ioctl. When /proc/frameblocker is "1" and
// the caller is composer, we copy_to_user a new value into offset 12 (ion_fd)
// BEFORE the driver's real handler runs. The driver imports our fd, gets its
// MVA, stores the buf_info, and the OVL hardware later scans our pixels. The
// ioctl continues normally — no skip, no fake return — so composer's fence
// chain stays intact and nothing retries.
//
// The daemon's own ion buffer is handed to us via /proc/frameblocker_srcfd
// (fd number in ASCII). We hold a reference via get_file() and install it in
// composer's fd table at slot 900 (via __alloc_fd + rcu_assign_pointer on
// files_struct.fdt->fd[]). See "GOTCHAS" below for why fd_install() alone
// doesn't work.
//
// ============================================================================
// /proc INTERFACE
// ============================================================================
//   echo 1  > /proc/frameblocker        -> install our fd in composer, block ON
//   echo 0  > /proc/frameblocker        -> remove fd, block OFF
//   echo N  > /proc/frameblocker_srcfd  -> daemon feeds its ion fd (N >= 0)
//   echo -1 > /proc/frameblocker_srcfd  -> clear the fed fd
//   cat     /proc/frameblocker          -> reads state + counters
//
// ============================================================================
// THINGS WE TRIED THAT DID NOT WORK (so you don't waste time on them)
// ============================================================================
//
// 1. SKIPPING THE IOCTL (fake-success + jump to LR).
//    First approach: pre_handler sets regs->regs[0] = 0; regs->pc = regs->regs[30];
//    return 1. Composer's PREPARE_INPUT_BUFFER never runs. Result: panel freezes
//    (shows last frame) but composer enters a retry storm at ~450 commits/sec
//    because its present fence never fires. Battery burn, CPU burn, and after
//    ~5 seconds of no updates the panel goes fully black (idle manager).
//    Also: THE COMMIT CMD WE SKIP ALSO CARRIES THE FENCE SIGNAL, so the fence
//    never fires and SF blocks. Skipping the ioctl is a dead end.
//
// 2. SKIPPING A DIFFERENT CMD (0x40584fdd = DISP_IOCTL_FRAME_CONFIG).
//    Same result — panel freezes then black. Do not skip. The ioctl that
//    actually drives the panel is FRAME_CONFIG, not PREPARE_INPUT_BUFFER.
//
// 3. Faking a "trigger" via primary_display_trigger(0, NULL, 0).
//    Symbol resolved OK, kthread starts, forces a refresh every ~11ms.
//    Effect: on video apps (which submit every frame) freeze works instantly.
//    On idle apps (launcher) still ~3-4 second delay, then black. Cause:
//    primary_display_trigger re-runs the LAST config the driver has. On launcher
//    composer hasn't submitted in a while so the last config is stale. Kthread
//    re-firing a stale config doesn't help. Removed.
//
// 4. MULTI-LAYER FILTERING.
//    Theory was: composer submits one PREPARE per layer (app, status bar, nav
//    bar), swapping ALL of them makes the system UI layers point at our buffer.
//    We dumped layer_id from offset 4 — it is ALWAYS 0 and layer_en is ALWAYS 1.
//    Single layer. Filtering by layer is unnecessary.
//
// 5. ION ALIGNMENT (alloc.align = 64).
//    MTK CTS hints that layers can require 64-byte alignment of the buffer
//    start address. Tried it. No change.
//
// 6. STRIDE / HEIGHT CHANGES (1080 / 1088 / 2460 / 2464 / 2560 / 2500 / 2600).
//    Buffer stride and row count have been varied exhaustively. The wrap we
//    see is invariant under all of them.
//
// 7. TRIPLE-SLAB LAYOUT (1088 x 7392, our frame copied into all 3 slabs).
//    fb0 virtual_size reports 1088 x 7392 = 3 x 2464, suggesting triple-buffer.
//    Copied our frame into every slab. Wrap still present.
//
// 8. TOUCH-LAYER-SPECIFIC TEST (unique colored bands).
//    Painted unique 100-row color bands. What we saw, top to bottom:
//      rows 0..99     red
//      rows 100..199  green
//      ... correct order up to row 799 (white)
//      rows 800..~2429 grey  (correct)
//      rows ~2430..2459 MAGENTA  <-- wrap back to row 0 of the buffer
//    This proves the driver reads ~2430 rows of our buffer, then RESTARTS
//    at row 0. It is a genuine vertical wrap, not a stride/shear issue.
//
// 9. FORCING src_height = 1000 IN FRAME_CONFIG.
//    Wrote 1000 over input_cfg[0].src_height in every FRAME_CONFIG ioctl while
//    blocking. Result: top 1000 rows of the panel showed our content, the rest
//    fell through to composer's own content. This PROVES:
//      (a) the driver honors src_height
//      (b) the wrap we see at ~2430 is NOT src_height related — it happens
//          BELOW whatever src_height the driver is using
//
// 10. FORCING src_height = 2430.
//     Result: content stops at 2430, below that is composer's own grey +
//     flickering rows. Confirms the driver respects whatever src_height it
//     is told, and that the wrap at ~2430 exists even when we ask for 2430.
//     The wrap is happening INSIDE whatever internal pipeline the driver has
//     between src_height and the panel scan-out.
//
// ============================================================================
// WHAT WE KNOW FOR SURE
// ============================================================================
// - ic 0x40244fcc = PREPARE_INPUT_BUFFER is a per-frame call from composer.
//   It only registers the fd and returns a fence/buffer index. It carries NO
//   width/height/pitch. The geometry lives in FRAME_CONFIG (0x40584fdd).
//
// - FRAME_CONFIG struct disp_frame_cfg_t at arg contains input_cfg[0] with:
//     src_fmt     = RGBA8888 (0x0b04)
//     src_pitch   = 1088
//     src_width   = 1080
//     src_height  = 2460
//     src_offset  = 0,0
//     tgt_width   = 1080
//     tgt_height  = 2460
//     layer_id    = 0
//     layer_enable= 1
//   That matches our buffer layout exactly. Offsets within the input_cfg:
//     src_fmt     : 84  (0x54)
//     src_pitch   : 96  (0x60)
//     src_width   : 116 (0x74)
//     src_height  : 124 (0x7c)
//     src_offset_x: 120 (0x78)
//     src_offset_y: 122 (0x7a)
//     tgt_width   : 130 (0x82)
//     tgt_height  : 132 (0x84)
//
// - Composer retries if we skip the ioctl. Skip is not an option. Swap-and-let-
//   run is the only approach that keeps the fence chain intact.
//
// - fd numbers are per-process. We install our fd at slot 900 in COMPOSER's
//   fd table via __alloc_fd + direct write to fdt->fd[slot]. fd_install() alone
//   does NOT work — it writes to current->files, which is the caller of the
//   /proc write (the daemon), not composer. We learned this the hard way
//   (driver got "can't import ion handle fd=902" and screen went black).
//
// - copy_from_user / copy_to_user inside kprobe pre_handler is risky
//   (page fault under preemption-off = crash). It works here because the arg
//   page is resident (composer just wrote it) but it's a latent bug. If you
//   ever add more fields to the swap, consider probing a point where you can
//   sleep, or pin the page first.
//
// - find_composer_task() runs without rcu_read_lock / get_task_struct. In
//   practice composer's task doesn't disappear mid-ioctl, but it's sloppy.
//
// ============================================================================
// OPEN PROBLEM — THE ~2430 ROW WRAP
// ============================================================================
// After exhaustive testing, our best model is:
//   - Driver reads exactly src_height rows from our buffer (verified).
//   - Below that, it wraps to buffer row 0 for a few rows, then goes to
//     whatever composer's own buffers were.
//   - The wrap point (~2430) is invariant under src_height, stride, buffer
//     size, and slab count.
//
// Hypotheses we did NOT get to test:
//   A. Live OVL hardware registers (L0_SRC_SIZE, L0_PITCH, L0_ADDR, L0_OFFSET)
//      while frozen. This would show what the hardware is ACTUALLY programmed
//      with. Requires /d/dispsys or /sys/kernel/debug/dispsys access, or a
//      register dump helper for this specific kernel.
//   B. The driver's internal buf_info list may have a cached geometry from an
//      earlier (composer-original) buffer that overrides our swap on some code
//      path. `disp_sync_prepare_buf` in mtkfb_fence.c is where the MVA is
//      stored; `primary_frame_cfg_input` in primary_display.c is where the OVL
//      registers are programmed.
//   C. There may be a `src_offset_y` we're not setting that the driver uses to
//      shift the buffer. Composer passes 0 but our swapped buffer might need
//      a different value depending on how the driver indexes into buf_infos.
//   D. The panel itself may not be 2460 rows. fb0 reports 1088 x 7392 = 3 x
//      2464. Maybe the panel is really 2464 tall and 4 rows are silent padding
//      the driver adds, pushing our content off the bottom.
//
// ============================================================================
// REFERENCES
// ============================================================================
// Kernel source tree (extracted, not this phone's exact revision):
//   drivers/misc/mediatek/video/mt6768/videox/mtk_disp_mgr.c
//   drivers/misc/mediatek/video/mt6768/videox/mtkfb_fence.c
//   drivers/misc/mediatek/video/mt6768/videox/primary_display.c
//   drivers/misc/mediatek/video/include/disp_session.h
//
// Userspace daemon side (GlassSnap.cc / PatternScreen.cc in UIMD):
//   Allocates ion from heap 10 (ION_HEAP_TYPE_MULTIMEDIA), size = stride*h*4.
//   Stride is 1088 on this panel (fb0 virtual_size reports 1088 as width).
//   Feeds its fd to /proc/frameblocker_srcfd, then writes "1" to
//   /proc/frameblocker to freeze. On exit, writes "0" then "-1" and closes.
//
// ============================================================================
// END OF NOTES
// ============================================================================

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/sched.h>
#include <linux/sched/mm.h>
#include <linux/kallsyms.h>
#include <linux/string.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/fdtable.h>
#include <linux/file.h>
#include <linux/rcupdate.h>

#define CMD_PREPARE_INPUT 0x40244fccUL
#define CMD_FRAME_CONFIG  0x40584fddUL
#define DUMP_SIZE         200
#define ION_FD_OFFSET     12
#define OUR_FD_SLOT       900
#define PROC_MAIN         "frameblocker"
#define PROC_SRCFD        "frameblocker_srcfd"

typedef unsigned long (*kallsyms_lookup_name_t)(const char *name);
typedef int (*get_cmdline_fn_t)(struct task_struct *, char *, int);
typedef struct files_struct *(*get_files_struct_fn_t)(struct task_struct *);
typedef void (*put_files_struct_fn_t)(struct files_struct *);
typedef int (*__close_fd_fn_t)(struct files_struct *, unsigned int);
typedef int (*__alloc_fd_fn_t)(struct files_struct *, unsigned int, unsigned int, unsigned int);
static kallsyms_lookup_name_t g_klookup;
static get_cmdline_fn_t g_get_cmdline;
static get_files_struct_fn_t g_get_files_struct;
static put_files_struct_fn_t g_put_files_struct;
static __close_fd_fn_t g___close_fd;
static __alloc_fd_fn_t g___alloc_fd;

static struct kprobe kp_mgr_ioctl;
static struct proc_dir_entry *g_proc_main;
static struct proc_dir_entry *g_proc_srcfd;

static bool blocking = false;
static struct file *g_daemon_file = NULL;
static struct files_struct *g_composer_files = NULL;
static unsigned int g_installed_fd = 0;
static unsigned long h_total = 0;
static unsigned long h_swaps = 0;
// function:ResolveKallsyms — resolves kallsyms_lookup_name + helpers. calls: register_kprobe, unregister_kprobe.
static int ResolveKallsyms(void) {
    struct kprobe kp;
    int ret;
    memset(&kp, 0, sizeof(kp));
    kp.symbol_name = "kallsyms_lookup_name";
    ret = register_kprobe(&kp);
    if (ret < 0) return ret;
    g_klookup = (kallsyms_lookup_name_t)kp.addr;
    unregister_kprobe(&kp);

    g_get_cmdline      = (get_cmdline_fn_t)g_klookup("get_cmdline");
    g_get_files_struct = (get_files_struct_fn_t)g_klookup("get_files_struct");
    g_put_files_struct = (put_files_struct_fn_t)g_klookup("put_files_struct");
    g___close_fd       = (__close_fd_fn_t)g_klookup("__close_fd");
    g___alloc_fd       = (__alloc_fd_fn_t)g_klookup("__alloc_fd");
    return 0;
}

// function:is_composer_thread — true if current comm/cmdline contains "composer". calls: get_task_mm, g_get_cmdline, mmput.
static int is_composer_thread(void) {
    struct mm_struct *mm;
    char cmdline[256];
    int n;
    if (strstr(current->comm, "composer")) return 1;
    if (!g_get_cmdline) return 0;
    mm = get_task_mm(current);
    if (!mm) return 0;
    n = g_get_cmdline(current, cmdline, sizeof(cmdline));
    mmput(mm);
    if (n <= 0) return 0;
    return strstr(cmdline, "composer") ? 1 : 0;
}

// function:find_composer_task — first task whose comm/cmdline contains "composer". calls: get_task_mm, g_get_cmdline, mmput.
static struct task_struct *find_composer_task(void) {
    struct task_struct *p;
    for_each_process(p) {
        if (strstr(p->comm, "composer")) return p;
        if (g_get_cmdline) {
            struct mm_struct *mm = get_task_mm(p);
            if (mm) {
                char buf[256];
                int n = g_get_cmdline(p, buf, sizeof(buf));
                mmput(mm);
                if (n > 0 && strstr(buf, "composer")) return p;
            }
        }
    }
    return NULL;
}

// function:install_fd_in_composer — installs held file at slot in composer's fdtable. calls: find_composer_task, g_get_files_struct, g___alloc_fd, get_file, rcu_assign_pointer.
static int install_fd_in_composer(void) {
    struct task_struct *comp;
    struct files_struct *files;
    struct fdtable *fdt;
    unsigned int slot;

    if (g_installed_fd) return 0;
    if (!g_daemon_file) return -EINVAL;
    if (!g_get_files_struct || !g___alloc_fd) return -EINVAL;

    comp = find_composer_task();
    if (!comp) return -ENOENT;

    files = g_get_files_struct(comp);
    if (!files) return -ENOENT;

    slot = g___alloc_fd(files, OUR_FD_SLOT, OUR_FD_SLOT + 100, 0);
    if ((int)slot < 0) { g_put_files_struct(files); return -EBUSY; }

    get_file(g_daemon_file);
    spin_lock(&files->file_lock);
    fdt = files_fdtable(files);
    rcu_assign_pointer(fdt->fd[slot], g_daemon_file);
    spin_unlock(&files->file_lock);

    g_composer_files = files;
    g_installed_fd = slot;
    pr_info("FrameBlocker: installed daemon fd in composer slot=%u\n", slot);
    return 0;
}

// function:remove_fd_from_composer — removes installed fd, drops refs. calls: g___close_fd, g_put_files_struct.
static void remove_fd_from_composer(void) {
    if (!g_installed_fd || !g_composer_files) return;
    if (g___close_fd)
        g___close_fd(g_composer_files, g_installed_fd);
    g_put_files_struct(g_composer_files);
    g_composer_files = NULL;
    g_installed_fd = 0;
    pr_info("FrameBlocker: removed daemon fd from composer\n");
}

// function:mgr_ioctl_pre — for cmd 0x40244fcc from composer, rewrites ion_fd to our slot. calls: is_composer_thread, copy_to_user.
static int mgr_ioctl_pre(struct kprobe *p, struct pt_regs *regs) {
    unsigned long cmd = (unsigned long)regs->regs[1];
    unsigned long arg = (unsigned long)regs->regs[2];
    int our_fd;

    h_total++;

    if (!blocking) return 0;
    if (cmd != CMD_PREPARE_INPUT) return 0;
    if (!g_installed_fd) return 0;
    if (!is_composer_thread()) return 0;

    our_fd = (int)g_installed_fd;
    if (copy_to_user((void __user *)(arg + ION_FD_OFFSET),
                     &our_fd, sizeof(int))) {
        pr_info("FrameBlocker: copy_to_user failed\n");
        return 0;
    }
    h_swaps++;
    if ((h_swaps % 100) == 1) {
        int layer_id = -1;
        if (copy_from_user(&layer_id, (void __user *)(arg + 4), sizeof(int)))
            layer_id = -1;
        pr_info("FrameBlocker: SWAP #%lu (fd=%d layer=%d)\n", h_swaps, our_fd, layer_id);
    }
    return 0;
}

// function:proc_srcfd_write — daemon writes its ion fd number; we hold a ref. calls: fdget, get_file, fdput, fput.
static ssize_t proc_srcfd_write(struct file *file, const char __user *ubuf,
                                size_t count, loff_t *ppos) {
    char buf[16];
    long fdnum;
    struct fd f;
    if (count == 0 || count >= sizeof(buf)) return -EINVAL;
    if (copy_from_user(buf, ubuf, count)) return -EFAULT;
    buf[count] = '\0';
    if (kstrtol(buf, 10, &fdnum) != 0) return -EINVAL;
    if (fdnum < 0) {
        if (g_daemon_file) { fput(g_daemon_file); g_daemon_file = NULL; }
        return count;
    }
    f = fdget((unsigned int)fdnum);
    if (!f.file) return -EBADF;
    if (g_daemon_file) fput(g_daemon_file);
    g_daemon_file = get_file(f.file);
    fdput(f);
    pr_info("FrameBlocker: daemon fd %ld captured\n", fdnum);
    return count;
}

// function:proc_srcfd_read — reports whether a daemon fd is held. calls: snprintf, copy_to_user.
static ssize_t proc_srcfd_read(struct file *file, char __user *ubuf,
                               size_t count, loff_t *ppos) {
    char buf[32];
    int len;
    if (*ppos > 0) return 0;
    len = snprintf(buf, sizeof(buf), "%d\n", g_daemon_file ? 1 : 0);
    if (len < 0) return -EIO;
    if ((size_t)len > count) len = count;
    if (copy_to_user(ubuf, buf, len)) return -EFAULT;
    *ppos += len;
    return len;
}

static const struct file_operations g_srcfd_fops = {
    .owner = THIS_MODULE,
    .read  = proc_srcfd_read,
    .write = proc_srcfd_write,
};

// function:proc_main_write — "1" installs + enables, "0" disables + removes. calls: install_fd_in_composer, remove_fd_from_composer.
static ssize_t proc_main_write(struct file *file, const char __user *ubuf,
                               size_t count, loff_t *ppos) {
    char buf[16];
    if (count == 0 || count >= sizeof(buf)) return -EINVAL;
    if (copy_from_user(buf, ubuf, count)) return -EFAULT;
    buf[count] = '\0';

    if (buf[0] == '1') {
        if (!g_daemon_file) { pr_info("FrameBlocker: no daemon fd set, refuse\n"); return -EINVAL; }
        if (install_fd_in_composer() != 0) { pr_info("FrameBlocker: install failed\n"); return -EIO; }
        blocking = true;
        pr_info("FrameBlocker: ON (slot=%u)\n", g_installed_fd);
    } else if (buf[0] == '0') {
        blocking = false;
        remove_fd_from_composer();
        pr_info("FrameBlocker: OFF\n");
    } else return -EINVAL;
    return count;
}

// function:proc_main_read — reports state + counters. calls: snprintf, copy_to_user.
static ssize_t proc_main_read(struct file *file, char __user *ubuf,
                              size_t count, loff_t *ppos) {
    char buf[128];
    int len;
    if (*ppos > 0) return 0;
    len = snprintf(buf, sizeof(buf),
                   "blocking=%d slot=%u swaps=%lu total=%lu daemonfd=%d\n",
                   blocking ? 1 : 0, g_installed_fd, h_swaps, h_total,
                   g_daemon_file ? 1 : 0);
    if (len < 0) return -EIO;
    if ((size_t)len > count) len = count;
    if (copy_to_user(ubuf, buf, len)) return -EFAULT;
    *ppos += len;
    return len;
}

static const struct file_operations g_main_fops = {
    .owner = THIS_MODULE,
    .read  = proc_main_read,
    .write = proc_main_write,
};

// function:FrameBlocker_init — resolves helpers, arms kprobe, creates /proc entries. calls: ResolveKallsyms, register_kprobe, proc_create.
static int __init FrameBlocker_init(void) {
    int ret;

    ret = ResolveKallsyms();
    if (ret < 0 || !g_klookup) {
        pr_info("FrameBlocker: kallsyms_lookup_name not found (%d)\n", ret);
        return -1;
    }
    pr_info("FrameBlocker: helpers cmdline=%d files=%d put=%d close=%d alloc=%d\n",
            g_get_cmdline ? 1 : 0, g_get_files_struct ? 1 : 0,
            g_put_files_struct ? 1 : 0, g___close_fd ? 1 : 0,
            g___alloc_fd ? 1 : 0);

    kp_mgr_ioctl.symbol_name = "mtk_disp_mgr_ioctl";
    kp_mgr_ioctl.pre_handler = mgr_ioctl_pre;
    ret = register_kprobe(&kp_mgr_ioctl);
    pr_info("FrameBlocker: armed ret=%d cmd=0x%lx\n",
            ret, (unsigned long)CMD_PREPARE_INPUT);

    g_proc_main  = proc_create(PROC_MAIN,  0666, NULL, &g_main_fops);
    g_proc_srcfd = proc_create(PROC_SRCFD, 0666, NULL, &g_srcfd_fops);
    pr_info("FrameBlocker: proc main=%d srcfd=%d\n",
            g_proc_main ? 1 : 0, g_proc_srcfd ? 1 : 0);
    return 0;
}

// function:FrameBlocker_exit — removes /proc, unregisters kprobe, drops refs. calls: remove_proc_entry, unregister_kprobe, fput.
static void __exit FrameBlocker_exit(void) {
    remove_fd_from_composer();
    if (g_daemon_file) { fput(g_daemon_file); g_daemon_file = NULL; }
    if (g_proc_main)  remove_proc_entry(PROC_MAIN, NULL);
    if (g_proc_srcfd) remove_proc_entry(PROC_SRCFD, NULL);
    unregister_kprobe(&kp_mgr_ioctl);
    pr_info("FrameBlocker: unloaded\n");
}

module_init(FrameBlocker_init);
module_exit(FrameBlocker_exit);
MODULE_LICENSE("GPL");