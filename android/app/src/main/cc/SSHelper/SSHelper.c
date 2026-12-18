// SSHelper — kernel module that kretprobes getname_flags post-return, reading the
// kernel-side path every path syscall (openat/statx/faccessat/newfstatat) copies
// before any DAC/MAC check. Logs whenever the path starts with /proc/ssh (also
// catches /proc/ssh/hi_module and deeper). No fake files, no blocking.
// Built against fire_kernel 4.19.191 for MT6768 / aarch64.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/proc_fs.h>
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/string.h>
#include <linux/err.h>
#include <linux/namei.h>
#include <linux/workqueue.h>
#include <linux/slab.h>

#define SS_HELPER_MAX_CMD 256

typedef unsigned long (*kallsyms_lookup_name_fn_t)(const char *name);
typedef ssize_t (*selset_handle_command_fn_t)(const char *cmd);

static kallsyms_lookup_name_fn_t g_klookup;
static selset_handle_command_fn_t g_selset_cmd;

// ss_work — one queued forward job: work struct + the command string to write to /proc/selset.
struct ss_work {
	struct work_struct work;
	char cmd[SS_HELPER_MAX_CMD];
};

// ss_wq — workqueue that writes queued commands to /proc/selset from process context.
static struct workqueue_struct *ss_wq;

// krp_getname_flags — kretprobe handle for getname_flags; ret_handler fires on
// true function return so regs_return_value() gives us the struct filename *.
static struct kretprobe krp_getname_flags = {
	.maxactive = 1024,
};
// getname_flags_hits — count of /proc/ssh matches, read via /proc/sshelper.
static atomic64_t getname_flags_hits = ATOMIC64_INIT(0);
// proc_entry — /proc/sbhelper handle, created in init, removed in exit.
static struct proc_dir_entry *proc_entry;

// ss_work_func — workqueue worker; calls the exported selset_handle_command
// with the queued string so no SELinux check ever runs. retries lookup if null.
// calls: g_klookup, g_selset_cmd, kfree, pr_info.
static void ss_work_func(struct work_struct *w)
{
	struct ss_work *sw = container_of(w, struct ss_work, work);
	ssize_t n;

	if (!g_selset_cmd && g_klookup)
		g_selset_cmd = (selset_handle_command_fn_t)g_klookup("selset_handle_command");

	if (!g_selset_cmd) {
		pr_info("SSHelper: selset_handle_command not resolved, dropping '%s'\n", sw->cmd);
		kfree(sw);
		return;
	}

	n = g_selset_cmd(sw->cmd);
	pr_info("SSHelper: forwarded '%s' ret=%zd\n", sw->cmd, n);
	kfree(sw);
}

// getname_flags_ret — kretprobe ret_handler on getname_flags; queues anything
// under /proc/ssh/ for forwarding to /proc/selset (first _ or ~ seen is the split char, others literal).
// calls: kzalloc, queue_work, pr_info.
static int getname_flags_ret(struct kretprobe_instance *ri, struct pt_regs *regs)
{
	struct filename *fn;
	struct ss_work *sw;
	const char *sub;
	unsigned long rv;
	int len;
	int i;

	rv = regs_return_value(regs);
	if (IS_ERR((void *)rv))
		return 0;

	fn = (struct filename *)rv;
	if (!fn || !fn->name)
		return 0;

	if (strncmp(fn->name, "/proc/ssh", 9) != 0)
		return 0;

	atomic64_inc(&getname_flags_hits);

	if (fn->name[9] != '/')
		return 0;

	sub = fn->name + 10;
	if (*sub == '\0') {
		pr_info("SSHelper: hit path=%s\n", fn->name);
		return 0;
	}

	sw = kzalloc(sizeof(*sw), GFP_ATOMIC);
	if (!sw)
		return 0;

	INIT_WORK(&sw->work, ss_work_func);

	len = strlen(sub);
	if (len >= SS_HELPER_MAX_CMD)
		len = SS_HELPER_MAX_CMD - 1;

	{
		char sep = '\0';
		for (i = 0; i < len; i++) {
			char c = sub[i];
			if (c == '/')
				break;
			if (sep == '\0' && (c == '_' || c == '~'))
				sep = c;
			sw->cmd[i] = (sep != '\0' && c == sep) ? ' ' : c;
		}
	}
	sw->cmd[i] = '\0';

	queue_work(ss_wq, &sw->work);
	return 0;
}


// proc_read — /proc/sshelper read, dumps getname_flags match count. calls: snprintf, copy_to_user.
static ssize_t proc_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
	char tmp[64];
	int len;

	if (*ppos > 0)
		return 0;

	len = snprintf(tmp, sizeof(tmp),
		       "getname_flags_hits=%lld\n",
		       (long long)atomic64_read(&getname_flags_hits));

	if (len > (int)count)
		len = count;
	if (copy_to_user(buf, tmp, len))
		return -EFAULT;

	*ppos += len;
	return len;
}

// proc_fops — file operations table for /proc/sshelper, read only.
static const struct file_operations proc_fops = {
	.owner = THIS_MODULE,
	.read  = proc_read,
};

// SSHelper_init — registers getname_flags post-hook and creates /proc/sshelper. calls: register_kretprobe, proc_create, pr_info.
static int __init SSHelper_init(void)
{
	int ret;
	struct kprobe kp;

	memset(&kp, 0, sizeof(kp));
	kp.symbol_name = "kallsyms_lookup_name";
	ret = register_kprobe(&kp);
	if (ret < 0) {
		pr_info("SSHelper: resolve kallsyms_lookup_name failed ret=%d\n", ret);
		return ret;
	}
	g_klookup = (kallsyms_lookup_name_fn_t)kp.addr;
	unregister_kprobe(&kp);

	if (!g_klookup) {
		pr_info("SSHelper: kallsyms_lookup_name null\n");
		return -EFAULT;
	}

	g_selset_cmd = (selset_handle_command_fn_t)g_klookup("selset_handle_command");
	if (!g_selset_cmd)
		pr_info("SSHelper: selset_handle_command not in kallsyms yet, will retry per-call\n");

	ss_wq = alloc_workqueue("sshelper_wq", WQ_UNBOUND, 1);
	if (!ss_wq) {
		pr_info("SSHelper: alloc_workqueue failed\n");
		return -ENOMEM;
	}

	krp_getname_flags.kp.symbol_name = "getname_flags";
	krp_getname_flags.handler = getname_flags_ret;
	ret = register_kretprobe(&krp_getname_flags);
	if (ret) {
		pr_info("SSHelper: getname_flags kretprobe failed ret=%d\n", ret);
		destroy_workqueue(ss_wq);
		ss_wq = NULL;
		return ret;
	}

	proc_entry = proc_create("sshelper", 0444, NULL, &proc_fops);
	if (!proc_entry) {
		pr_info("SSHelper: proc_create failed\n");
		unregister_kretprobe(&krp_getname_flags);
		destroy_workqueue(ss_wq);
		ss_wq = NULL;
		return -ENOMEM;
	}

	pr_info("SSHelper: loaded, getname_flags post-hook armed\n");
	return 0;
}

// SSHelper_exit — unregisters getname_flags kretprobe, flushes+destroys workqueue, removes /proc/sshelper. calls: unregister_kretprobe, flush_workqueue, destroy_workqueue, remove_proc_entry, pr_info.
static void __exit SSHelper_exit(void)
{
	if (proc_entry) {
		remove_proc_entry("sshelper", NULL);
		proc_entry = NULL;
	}
	unregister_kretprobe(&krp_getname_flags);
	if (ss_wq) {
		flush_workqueue(ss_wq);
		destroy_workqueue(ss_wq);
		ss_wq = NULL;
	}
	pr_info("SSHelper: unloaded\n");
}

module_init(SSHelper_init);
module_exit(SSHelper_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("admin");
MODULE_DESCRIPTION("SSHelper — getname_flags post-hook logger for /proc/ssh paths");