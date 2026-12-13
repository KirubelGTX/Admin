// sysrw.c — kernel module that clears SB_RDONLY on the ext4 superblock
// backing /system so userspace can remount it rw while the phone is alive.
// Writes "1" to /proc/sysrw to unlock, "0" to re-lock, read shows state.
// Built against the extracted fire_kernel 4.19.191 source tree.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/namei.h>
#include <linux/mount.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/blkdev.h>

#define PROC_NAME "sysrw"
#define TARGET_PATH "/system"

static struct proc_dir_entry *g_proc;
static int g_unlocked = 0;

// function:unlock_superblock — clears SB_RDONLY on the sb of TARGET_PATH and clears the backing bdev's read-only flags. calls: kern_path, path_put, set_disk_ro.
static int unlock_superblock(void) {
    struct path p;
    struct super_block *sb;
    int ret = kern_path(TARGET_PATH, LOOKUP_FOLLOW, &p);
    if (ret) {
        pr_info("sysrw: kern_path(%s) failed %d\n", TARGET_PATH, ret);
        return ret;
    }
    sb = p.dentry->d_sb;
    if (!sb) {
        path_put(&p);
        pr_info("sysrw: no superblock for %s\n", TARGET_PATH);
        return -EINVAL;
    }
    pr_info("sysrw: sb=%px fs=%s flags=0x%lx\n", sb, sb->s_type->name, sb->s_flags);
    sb->s_flags &= ~SB_RDONLY;
    if (sb->s_bdev) {
        if (sb->s_bdev->bd_disk) {
            set_disk_ro(sb->s_bdev->bd_disk, 0);
        }
        pr_info("sysrw: bdev cleared\n");
    }
    pr_info("sysrw: sb flags now 0x%lx\n", sb->s_flags);
    path_put(&p);
    return 0;
}

// function:relock_superblock — sets SB_RDONLY back on the sb of TARGET_PATH. calls: kern_path, path_put.
static int relock_superblock(void) {
    struct path p;
    struct super_block *sb;
    int ret = kern_path(TARGET_PATH, LOOKUP_FOLLOW, &p);
    if (ret) return ret;
    sb = p.dentry->d_sb;
    if (!sb) { path_put(&p); return -EINVAL; }
    sb->s_flags |= SB_RDONLY;
    path_put(&p);
    pr_info("sysrw: relocked\n");
    return 0;
}

// function:proc_write — parses one byte: '1' unlock, '0' relock. calls: unlock_superblock, relock_superblock.
static ssize_t proc_write(struct file *file, const char __user *ubuf,
                          size_t count, loff_t *ppos) {
    char buf[8];
    if (count == 0 || count >= sizeof(buf)) return -EINVAL;
    if (copy_from_user(buf, ubuf, count)) return -EFAULT;
    buf[count] = '\0';

    if (buf[0] == '1') {
        int ret = unlock_superblock();
        g_unlocked = (ret == 0) ? 1 : 0;
    } else if (buf[0] == '0') {
        relock_superblock();
        g_unlocked = 0;
    } else {
        return -EINVAL;
    }
    return count;
}

// function:proc_read — reports current unlocked state. calls: snprintf, copy_to_user.
static ssize_t proc_read(struct file *file, char __user *ubuf,
                         size_t count, loff_t *ppos) {
    char buf[32];
    int len;
    if (*ppos > 0) return 0;
    len = snprintf(buf, sizeof(buf), "unlocked=%d\n", g_unlocked);
    if (len < 0) return -EIO;
    if ((size_t)len > count) len = count;
    if (copy_to_user(ubuf, buf, len)) return -EFAULT;
    *ppos += len;
    return len;
}

static const struct file_operations g_fops = {
    .owner = THIS_MODULE,
    .read  = proc_read,
    .write = proc_write,
};

// function:SysrwInit — creates /proc/sysrw. calls: proc_create.
static int __init SysrwInit(void) {
    g_proc = proc_create(PROC_NAME, 0666, NULL, &g_fops);
    pr_info("sysrw: loaded, proc=%d\n", g_proc ? 1 : 0);
    return 0;
}

// function:SysrwExit — removes /proc entry. calls: remove_proc_entry.
static void __exit SysrwExit(void) {
    if (g_proc) remove_proc_entry(PROC_NAME, NULL);
    pr_info("sysrw: unloaded\n");
}

module_init(SysrwInit);
module_exit(SysrwExit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("clears SB_RDONLY on /system so userspace can remount rw");