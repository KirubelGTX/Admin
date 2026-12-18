// Main.c — SecureBox kernel module, step 1 skeleton.
// Loads cleanly, targets pid 1 hardcoded, logs to kernel ring buffer via
// pr_info, and logs unload. Does task lookup, mmap walk, marker scan, and
// value extraction. Built for aarch64 Linux 4.19.191.
// Module name: SecureBox. Init/exit only. License GPL.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/pid.h>
#include <linux/mm.h>
#include <linux/sched/mm.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include "Crypto.h"

static int p = 1;

// g_password — 64-byte kernel RAM buffer holding the extracted password.
// Never logged. AES key source for /proc/sb. 🔑
static char g_password[64];
static int  g_password_len = 0;

// g_proc_entry — /proc/sb file handle, created in init, removed in exit. 📄
static struct proc_dir_entry *g_proc_entry = NULL;

// g_roundkey — 240-byte AES-256 round key schedule expanded from g_password. 🗝️
static u8 g_roundkey[240];

// g_key_ready — true once roundkey expanded, gates /proc/sb. 🔒
static bool g_key_ready = false;

// function:find_target_task — looks up task_struct for pid, NULL if gone. calls: find_get_pid, get_pid_task, put_pid.
static struct task_struct *find_target_task(int pid) {
    struct pid *pidp;
    struct task_struct *task;
    if (pid <= 0) return NULL;
    pidp = find_get_pid(pid);
    if (!pidp) return NULL;
    task = get_pid_task(pidp, PIDTYPE_PID);
    put_pid(pidp);
    return task;
}

// function:log_vmas — walks mm->mmap list, logs first 20 regions + total count. calls: get_task_mm, down_read, up_read, mmput, pr_info.
static void log_vmas(struct task_struct *task) {
    struct mm_struct *mm = get_task_mm(task);
    struct vm_area_struct *vma;
    int count = 0;
    if (!mm) {
        pr_info("SecureBox: no mm for pid=%d\n", p);
        return;
    }
    down_read(&mm->mmap_sem);
    for (vma = mm->mmap; vma; vma = vma->vm_next) {
        count++;
        if (count <= 20) {
            pr_info("SecureBox: vma %d [0x%lx-0x%lx] flags=0x%lx\n",
                    count, vma->vm_start, vma->vm_end, vma->vm_flags);
        }
    }
    up_read(&mm->mmap_sem);
    mmput(mm);
    pr_info("SecureBox: total vmas=%d\n", count);
}

#define MARKER_START "__SECUREBOX_START__"
#define MARKER_END   "__SECUREBOX_END__"
#define SCAN_CHUNK   4096
#define SCAN_OVERLAP 32
#define SCAN_VMA_CAP (1024UL * 1024UL)

// function:scan_vma_for_marker — reads one vma in 4KB chunks, looks for marker, fills out_addr. calls: access_process_vm, memcmp, memmove.
static bool scan_vma_for_marker(struct task_struct *task, struct vm_area_struct *vma, unsigned long *out_addr) {
    size_t marker_len = strlen(MARKER_START);
    unsigned long pos = vma->vm_start;
    unsigned long end = vma->vm_end;
    size_t carry = 0;
    u8 *buf;
    if (end - pos > SCAN_VMA_CAP) end = pos + SCAN_VMA_CAP;
    buf = kmalloc(SCAN_CHUNK + SCAN_OVERLAP, GFP_KERNEL);
    if (!buf) return false;
    while (pos < end) {
        size_t want = end - pos;
        int n;
        size_t total;
        size_t i;
        if (want > SCAN_CHUNK) want = SCAN_CHUNK;
        n = access_process_vm(task, pos, buf + carry, (int)want, 0);
        if (n <= 0) break;
        total = carry + (size_t)n;
        for (i = 0; i + marker_len <= total; i++) {
            if (memcmp(buf + i, MARKER_START, marker_len) == 0) {
                *out_addr = pos - carry + i;
                kfree(buf);
                return true;
            }
        }
        {
            size_t keep = marker_len - 1;
            if (keep >= total) keep = total - 1;
            memmove(buf, buf + total - keep, keep);
            carry = keep;
        }
        pos += (size_t)n;
    }
    kfree(buf);
    return false;
}

// function:extract_value_after_marker — reads past start marker until end marker, stores value in g_password. calls: access_process_vm, memcmp, strlen, memset, memcpy.
static void extract_value_after_marker(struct task_struct *task, unsigned long marker_addr) {
    size_t start_len = strlen(MARKER_START);
    size_t end_len = strlen(MARKER_END);
    unsigned long val_addr = marker_addr + start_len;
    char buf[256];
    int n;
    size_t i;
    memset(buf, 0, sizeof(buf));
    n = access_process_vm(task, val_addr, buf, (int)(sizeof(buf) - 1), 0);
    if (n <= 0) {
        pr_info("SecureBox: value read failed\n");
        return;
    }
    for (i = 0; i + end_len <= (size_t)n; i++) {
        if (memcmp(buf + i, MARKER_END, end_len) == 0) {
            size_t copy = i;
            if (copy >= sizeof(g_password)) copy = sizeof(g_password) - 1;
            memcpy(g_password, buf, copy);
            g_password[copy] = '\0';
            g_password_len = (int)copy;
            return;
        }
    }
    pr_info("SecureBox: end marker not found after value\n");
}

// function:scan_all_vmas — walks every vma, scans for marker, logs hit or miss. calls: get_task_mm, down_read, up_read, mmput, scan_vma_for_marker, extract_value_after_marker, pr_info.
static void scan_all_vmas(struct task_struct *task) {
    struct mm_struct *mm = get_task_mm(task);
    struct vm_area_struct *vma;
    int idx = 0;
    bool found = false;
    if (!mm) {
        pr_info("SecureBox: scan aborted, no mm\n");
        return;
    }
    down_read(&mm->mmap_sem);
    for (vma = mm->mmap; vma; vma = vma->vm_next) {
        unsigned long addr = 0;
        idx++;
        if (!(vma->vm_flags & VM_WRITE)) continue;
        if (scan_vma_for_marker(task, vma, &addr)) {
            pr_info("SecureBox: marker found at 0x%lx (vma %d)\n", addr, idx);
            extract_value_after_marker(task, addr);
            found = true;
            break;
        }
    }
    up_read(&mm->mmap_sem);
    mmput(mm);
    if (!found) pr_info("SecureBox: marker not found in %d vmas\n", idx);
}

// function:SecureBoxCryptoSelfTest — runs FIPS-197 AES-256 vector, logs pass/fail. calls: CryptoSelfTest, pr_info.
static void SecureBoxCryptoSelfTest(void) {
    if (CryptoSelfTest()) pr_info("SecureBox: crypto self-test ok\n");
    else pr_info("SecureBox: crypto self-test FAILED\n");
}

// function:proc_sb_write — /proc/sb handler. Parses [8-byte LE addr][16-byte cipher], AES-256 ECB decrypt, validate 8 digits (X 4-digit + Y 4-digit) + 8-byte nonce, sum, format "%08d", echo nonce, encrypt, copy_to_user. Silent on every failure. calls: copy_from_user, CryptoDecryptBlock, CryptoEncryptBlock, copy_to_user.
static ssize_t proc_sb_write(struct file *file, const char __user *ubuf, size_t count, loff_t *ppos) {
    u8 payload[24];
    u8 cipher[16];
    u8 plain[16];
    u8 answer[16];
    u8 answer_cipher[16];
    u64 addr = 0;
    int i, x, y, sum;

    if (count != 24) return count;
    if (!g_key_ready) return count;
    if (copy_from_user(payload, ubuf, 24)) return count;
    memcpy(&addr, payload, 8);
    memcpy(cipher, payload + 8, 16);

    CryptoDecryptBlock(g_roundkey, cipher, plain);

    for (i = 0; i < 8; i++) {
        if (plain[i] < '0' || plain[i] > '9') return count;
    }
    x = (plain[0] - '0') * 1000 + (plain[1] - '0') * 100 + (plain[2] - '0') * 10 + (plain[3] - '0');
    y = (plain[4] - '0') * 1000 + (plain[5] - '0') * 100 + (plain[6] - '0') * 10 + (plain[7] - '0');
    sum = x + y;

    answer[0] = '0' + (sum / 10000000) % 10;
    answer[1] = '0' + (sum / 1000000) % 10;
    answer[2] = '0' + (sum / 100000) % 10;
    answer[3] = '0' + (sum / 10000) % 10;
    answer[4] = '0' + (sum / 1000) % 10;
    answer[5] = '0' + (sum / 100) % 10;
    answer[6] = '0' + (sum / 10) % 10;
    answer[7] = '0' + (sum % 10);
    memcpy(answer + 8, plain + 8, 8);

    CryptoEncryptBlock(g_roundkey, answer, answer_cipher);
    if (copy_to_user((void __user *)(uintptr_t)addr, answer_cipher, 16)) {
        return count;
    }
    return count;
}

static const struct file_operations g_proc_fops = {
    .owner = THIS_MODULE,
    .write = proc_sb_write,
};

// function:SecureBoxInit — module load, self-test, finds task, logs comm + vmas, scans marker, creates /proc/sb. calls: SecureBoxCryptoSelfTest, find_target_task, log_vmas, scan_all_vmas, proc_create, pr_info, put_task_struct.
static int __init SecureBoxInit(void) {
    struct task_struct *task;
    pr_info("SecureBox: loaded target pid=%d\n", p);
    SecureBoxCryptoSelfTest();
    task = find_target_task(p);
    if (!task) {
        pr_info("SecureBox: target pid=%d not found\n", p);
        return 0;
    }
    pr_info("SecureBox: target pid=%d found comm=%s\n", p, task->comm);
    log_vmas(task);
    scan_all_vmas(task);
    put_task_struct(task);

    if (g_password_len > 0) {
        u8 key[32];
        size_t n = (size_t)g_password_len;
        if (n > 32) n = 32;
        memset(key, 0, 32);
        memcpy(key, g_password, n);
        CryptoExpandKey(key, g_roundkey);
        g_key_ready = true;
        pr_info("SecureBox: password extracted\n");
    } else {
        pr_info("SecureBox: no password in target\n");
    }

    g_proc_entry = proc_create("sb", 0222, NULL, &g_proc_fops);
    if (!g_proc_entry) pr_info("SecureBox: /proc/sb create failed\n");
    else pr_info("SecureBox: /proc/sb ready\n");

    return 0;
}

// function:SecureBoxExit — module unload, removes /proc/sb and logs. calls: remove_proc_entry, pr_info.
static void __exit SecureBoxExit(void) {
    if (g_proc_entry) { remove_proc_entry("sb", NULL); g_proc_entry = NULL; }
    pr_info("SecureBox: unloaded\n");
}

module_init(SecureBoxInit);
module_exit(SecureBoxExit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("admin");
MODULE_DESCRIPTION("SecureBox: read a marked variable from a target process memory");