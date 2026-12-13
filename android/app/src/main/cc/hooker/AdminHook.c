// AdminHook.c — Stage 4b of the on-demand process injection kernel module.
// Actual dlopen call: RWX page holds stub + args + path, task_work hijacks PC,
// stub saves regs, calls dlopen inside target, restores regs, returns to orig PC.
// If target keeps printing 1..5 unchanged after hook write, ah.so is loaded.
// Resolves find_task_by_vpid + access_process_vm + task_work_add via kallsyms.
// Built against FireKernel 4.19.191 for MT6768 / Android 16 (aarch64).
// Page: 0x000 stub / 0x100 orig_pc / 0x108 dlopen_addr / 0x110 path_addr /
//       0x118 flags / 0x200 so_path string. proc_read step 50 = fully injected.
// calls: kprobe, kallsyms_lookup_name, task_work_add, vm_mmap, access_process_vm.
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/sched/mm.h>
#include <linux/cred.h>
#include <linux/kprobes.h>
#include <linux/kallsyms.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>
#include <linux/string.h>
#include <linux/mm.h>
#include <linux/elf.h>
#include <linux/dcache.h>
#include <linux/mman.h>
#include <linux/task_work.h>
#include <linux/ptrace.h>
#include <linux/err.h>
#include <linux/slab.h>

#define PROC_NAME "ah"
#define STAGE_STR "stage=2 parsed\n"

typedef unsigned long (*kallsyms_lookup_name_fn_t)(const char *name);
typedef struct task_struct *(*find_task_by_vpid_fn_t)(pid_t nr);
typedef int (*access_process_vm_fn_t)(struct task_struct *tsk, unsigned long addr, void *buf, int len, unsigned int gup_flags);
typedef int (*task_work_add_fn_t)(struct task_struct *task, struct callback_head *work, bool notify);

static kallsyms_lookup_name_fn_t g_klookup;
static find_task_by_vpid_fn_t    g_find_task_by_vpid;
static access_process_vm_fn_t    g_access_process_vm;
static task_work_add_fn_t        g_task_work_add;
static struct proc_dir_entry    *g_proc;

struct inject_ctx {
    struct callback_head work;
    struct task_struct  *task;
    unsigned long        dlopen_addr;
    char                 so_path[256];
};
static void inject_cb(struct callback_head *work);

// function:g_stub — aarch64 stub: save x0..x30, load path/flags/dlopen via adrp+ldr, blr dlopen, restore all regs, jump to orig_pc. verified by aarch64-as.
static const uint32_t g_stub[32] = {
    0xa9bf07e0, 0xa9bf0fe2, 0xa9bf17e4, 0xa9bf1fe6,
    0xa9bf27e8, 0xa9bf2fea, 0xa9bf37ec, 0xa9bf3fee,
    0xa9bf47f0, 0xa9bf4ff2, 0xa9bf7bfd,
    0x90000010, 0x91000210,
    0xf9408a00, 0xf9408e01, 0xf9408608,
    0xd63f0100,
    0xa8c17bfd, 0xa8c14ff2, 0xa8c147f0, 0xa8c13fee,
    0xa8c137ec, 0xa8c12fea, 0xa8c127e8, 0xa8c11fe6,
    0xa8c117e4, 0xa8c10fe2, 0xa8c107e0,
    0x90000010, 0x91000210, 0xf9408210,
    0xd61f0200
};

static char  g_last[256] = "no hooks yet\n";
static int   g_step      = 0;

// function:resolve_kallsyms — resolves kallsyms_lookup_name via self kprobe, then find_task_by_vpid. calls: register_kprobe, unregister_kprobe, kallsyms_lookup_name.
static int resolve_kallsyms(void) {
    struct kprobe kp;
    int ret;
    memset(&kp, 0, sizeof(kp));
    kp.symbol_name = "kallsyms_lookup_name";
    ret = register_kprobe(&kp);
    if (ret < 0) return ret;
    g_klookup = (kallsyms_lookup_name_fn_t)kp.addr;
    unregister_kprobe(&kp);
    if (!g_klookup) return -1;
    g_find_task_by_vpid = (find_task_by_vpid_fn_t)g_klookup("find_task_by_vpid");
    if (!g_find_task_by_vpid) return -1;
    g_access_process_vm = (access_process_vm_fn_t)g_klookup("access_process_vm");
    if (!g_access_process_vm) return -1;
    g_task_work_add = (task_work_add_fn_t)g_klookup("task_work_add");
    if (!g_task_work_add) return -1;
    return 0;
}

// function:proc_read — returns current step + last success/error message. calls: snprintf, copy_to_user.
static ssize_t proc_read(struct file *file, char __user *ubuf, size_t count, loff_t *ppos) {
    char buf[320];
    int len;
    if (*ppos > 0) return 0;
    len = snprintf(buf, sizeof(buf), "stage=2 step=%d\n%s", g_step, g_last);
    if (len < 0) return -EIO;
    if ((size_t)len > count) len = count;
    if (copy_to_user(ubuf, buf, len)) return -EFAULT;
    *ppos += len;
    return len;
}

// function:read_target — reads len bytes from target at addr into buf. calls: g_access_process_vm.
static bool read_target(struct task_struct *task, unsigned long addr, void *buf, size_t len) {
    int n;
    if (len == 0 || len > 0x10000) return false;
    n = g_access_process_vm(task, addr, buf, (int)len, 0);
    return n == (int)len;
}

// function:find_linker_vma — walks target VMA list, returns vm_start of linker64 at offset 0. calls: get_task_mm, down_read, up_read, mmput.
static unsigned long find_linker_vma(struct task_struct *task) {
    struct mm_struct *mm;
    struct vm_area_struct *vma;
    unsigned long base = 0;
    mm = get_task_mm(task);
    if (!mm) return 0;
    down_read(&mm->mmap_sem);
    for (vma = mm->mmap; vma; vma = vma->vm_next) {
        const char *name;
        if (!vma->vm_file) continue;
        if (vma->vm_pgoff != 0) continue;
        name = vma->vm_file->f_path.dentry->d_name.name;
        if (!name) continue;
        if (strcmp(name, "linker64") == 0) {
            base = vma->vm_start;
            break;
        }
    }
    up_read(&mm->mmap_sem);
    mmput(mm);
    return base;
}

// function:parse_elf_symbol — walks PT_DYNAMIC + .dynsym from target memory, returns base+st_value of want or 0. calls: read_target.
static unsigned long parse_elf_symbol(struct task_struct *task, unsigned long base, const char *want) {
    Elf64_Ehdr eh;
    Elf64_Phdr ph;
    Elf64_Dyn dyn;
    unsigned long dyn_addr = 0;
    unsigned long symtab = 0, strtab = 0, hash = 0;
    unsigned long nchain = 0;
    unsigned long result = 0;
    int i;

    if (!read_target(task, base, &eh, sizeof(eh))) { g_step = -15; return 0; }
    if (memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0) { g_step = -15; return 0; }
    if (eh.e_ident[EI_CLASS] != ELFCLASS64) { g_step = -15; return 0; }
    if (eh.e_phnum == 0 || eh.e_phnum > 128) { g_step = -15; return 0; }
    g_step = 16;

    for (i = 0; i < (int)eh.e_phnum; i++) {
        unsigned long phoff = base + eh.e_phoff + (unsigned long)i * eh.e_phentsize;
        if (!read_target(task, phoff, &ph, sizeof(ph))) continue;
        if (ph.p_type == PT_DYNAMIC) {
            dyn_addr = base + ph.p_vaddr;
            break;
        }
    }
    if (dyn_addr == 0) { g_step = -16; return 0; }
    g_step = 17;

    for (i = 0; i < 512; i++) {
        if (!read_target(task, dyn_addr + (unsigned long)i * sizeof(dyn), &dyn, sizeof(dyn))) break;
        if (dyn.d_tag == DT_NULL) break;
        if (dyn.d_tag == DT_SYMTAB) symtab = dyn.d_un.d_ptr;
        else if (dyn.d_tag == DT_STRTAB) strtab = dyn.d_un.d_ptr;
        else if (dyn.d_tag == DT_HASH) hash = dyn.d_un.d_ptr;
    }
    if (symtab == 0 || strtab == 0) { g_step = -17; return 0; }
    g_step = 18;

    if (symtab < base) symtab += base;
    if (strtab < base) strtab += base;
    if (hash != 0 && hash < base) hash += base;

    if (hash != 0) {
        uint32_t hdr[2];
        if (read_target(task, hash, hdr, sizeof(hdr))) nchain = hdr[1];
    }
    if (nchain == 0 || nchain > 65536) nchain = 8192;
    g_step = 19;

    for (i = 0; i < (int)nchain; i++) {
        Elf64_Sym sym;
        char symname[64];
        unsigned long symaddr = symtab + (unsigned long)i * sizeof(Elf64_Sym);
        if (!read_target(task, symaddr, &sym, sizeof(sym))) continue;
        if (sym.st_name == 0 || sym.st_value == 0) continue;
        if (!read_target(task, strtab + sym.st_name, symname, sizeof(symname) - 1)) continue;
        symname[sizeof(symname) - 1] = '\0';
        if (strcmp(symname, want) == 0) {
            result = base + sym.st_value;
            g_step = 20;
            break;
        }
    }
    if (result == 0) g_step = -19;
    return result;
}

// function:resolve_dlopen — finds linker64 base + resolves __loader_dlopen (or do_dlopen). calls: find_linker_vma, parse_elf_symbol.
static int resolve_dlopen(struct task_struct *task, unsigned long *out_base, unsigned long *out_addr) {
    unsigned long base = find_linker_vma(task);
    unsigned long addr;
    if (base == 0) { g_step = -15; return -ENOENT; }
    g_step = 15;
    *out_base = base;
    addr = parse_elf_symbol(task, base, "__loader_dlopen");
    if (addr == 0) addr = parse_elf_symbol(task, base, "do_dlopen");
    if (addr == 0) return -EINVAL;
    *out_addr = addr;
    g_step = 20;
    return 0;
}

// function:inject_cb — task_work callback: allocs RWX page, writes 26-instr stub + 5 data slots, hijacks regs->pc. calls: vm_mmap, access_process_vm, task_pt_regs, put_task_struct.
static void inject_cb(struct callback_head *work) {
    struct inject_ctx *ctx = container_of(work, struct inject_ctx, work);
    struct pt_regs *regs;
    unsigned long page_addr;
    unsigned long orig_pc;
    unsigned long slot;
    int n;

    if (current->flags & PF_EXITING) {
        g_step = -50;
        snprintf(g_last, sizeof(g_last), "target exiting, abort\n");
        goto out;
    }

    g_step = 39;
    page_addr = vm_mmap(NULL, 0, PAGE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
                        MAP_PRIVATE | MAP_ANONYMOUS, 0);
    if (IS_ERR_VALUE(page_addr)) {
        g_step = -39;
        snprintf(g_last, sizeof(g_last), "vm_mmap failed (%ld)\n", (long)page_addr);
        goto out;
    }

    regs = task_pt_regs(current);
    if (!regs) {
        g_step = -41;
        snprintf(g_last, sizeof(g_last), "task_pt_regs null\n");
        goto out;
    }
    orig_pc = regs->pc;

    n = g_access_process_vm(current, page_addr, (void *)g_stub, sizeof(g_stub), FOLL_WRITE);
    if (n != (int)sizeof(g_stub)) {
        g_step = -43;
        snprintf(g_last, sizeof(g_last), "stub write failed (%d)\n", n);
        goto out;
    }

    n = g_access_process_vm(current, page_addr + 0x100, &orig_pc, sizeof(orig_pc), FOLL_WRITE);
    if (n != (int)sizeof(orig_pc)) {
        g_step = -44;
        snprintf(g_last, sizeof(g_last), "orig_pc write failed (%d)\n", n);
        goto out;
    }

    slot = ctx->dlopen_addr;
    n = g_access_process_vm(current, page_addr + 0x108, &slot, sizeof(slot), FOLL_WRITE);
    if (n != (int)sizeof(slot)) {
        g_step = -45;
        snprintf(g_last, sizeof(g_last), "dlopen_addr write failed (%d)\n", n);
        goto out;
    }

    slot = page_addr + 0x200;
    n = g_access_process_vm(current, page_addr + 0x110, &slot, sizeof(slot), FOLL_WRITE);
    if (n != (int)sizeof(slot)) {
        g_step = -46;
        snprintf(g_last, sizeof(g_last), "path_addr write failed (%d)\n", n);
        goto out;
    }

    slot = 2;
    n = g_access_process_vm(current, page_addr + 0x118, &slot, sizeof(slot), FOLL_WRITE);
    if (n != (int)sizeof(slot)) {
        g_step = -47;
        snprintf(g_last, sizeof(g_last), "flags write failed (%d)\n", n);
        goto out;
    }

    n = g_access_process_vm(current, page_addr + 0x200, ctx->so_path, strlen(ctx->so_path) + 1, FOLL_WRITE);
    if (n != (int)(strlen(ctx->so_path) + 1)) {
        g_step = -48;
        snprintf(g_last, sizeof(g_last), "so_path write failed (%d)\n", n);
        goto out;
    }

    regs->pc = page_addr;
    g_step = 50;
    snprintf(g_last, sizeof(g_last),
             "injected page=0x%lx orig=0x%lx dlopen=0x%lx path=%s\n",
             page_addr, orig_pc, ctx->dlopen_addr, ctx->so_path);

out:
    put_task_struct(ctx->task);
    kfree(ctx);
}

// function:proc_write — parses "hook <so_path> <pid>", resolves dlopen, schedules inject_cb. calls: copy_from_user, sscanf, find_task_by_vpid, resolve_dlopen, task_work_add, kzalloc.
static ssize_t proc_write(struct file *file, const char __user *ubuf, size_t count, loff_t *ppos) {
    char buf[512];
    char so_path[256];
    char lcomm[16];
    int pid = 0;
    int n;
    int ltgid = 0;
    unsigned int luid = 0;
    struct task_struct *task;
    ssize_t orig_count = count;

    if (count == 0 || count >= sizeof(buf)) return -EINVAL;
    if (copy_from_user(buf, ubuf, count)) return -EFAULT;
    buf[count] = '\0';
    while (count > 0 && (buf[count - 1] == '\n' || buf[count - 1] == '\r')) {
        buf[--count] = '\0';
    }

    // mksh splits echo into two writes: content then newline.
    // silently succeed on empty write so shell exit code stays 0.
    if (count == 0) return orig_count;

    n = sscanf(buf, "hook %255s %d", so_path, &pid);
    if (n != 2) {
        pr_err("AdminHook: parse failed, expected 'hook <so_path> <pid>'\n");
        return -EINVAL;
    }

    if (pid <= 1) {
        pr_err("AdminHook: refused, pid %d <= 1\n", pid);
        return -EINVAL;
    }

    if (pid == current->pid) {
        pr_err("AdminHook: refused, pid %d is self\n", pid);
        return -EINVAL;
    }

    g_step = 3;
    rcu_read_lock();
    task = g_find_task_by_vpid(pid);
    if (!task) {
        rcu_read_unlock();
        g_step = -3;
        snprintf(g_last, sizeof(g_last), "pid %d not found\n", pid);
        return -ESRCH;
    }
    g_step = 4;
    ltgid = task->tgid;
    g_step = 5;
    luid  = task_uid(task).val;
    g_step = 6;
    strscpy(lcomm, task->comm, sizeof(lcomm));
    g_step = 7;
    get_task_struct(task);
    rcu_read_unlock();
    g_step = 8;
    {
        unsigned long lbase = 0, laddr = 0;
        struct inject_ctx *ctx;
        int rc = resolve_dlopen(task, &lbase, &laddr);

        if (rc != 0) {
            g_step = -20;
            snprintf(g_last, sizeof(g_last),
                     "dlopen_failed rc=%d gstep=%d\n", rc, g_step);
            put_task_struct(task);
            return orig_count;
        }

        ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
        if (!ctx) {
            g_step = -30;
            snprintf(g_last, sizeof(g_last), "kzalloc failed\n");
            put_task_struct(task);
            return orig_count;
        }
        ctx->task = task;
        ctx->dlopen_addr = laddr;
        strscpy(ctx->so_path, so_path, sizeof(ctx->so_path));
        init_task_work(&ctx->work, inject_cb);

        g_step = 30;
        rc = g_task_work_add(task, &ctx->work, true);
        if (rc < 0) {
            g_step = -31;
            snprintf(g_last, sizeof(g_last), "task_work_add failed rc=%d\n", rc);
            kfree(ctx);
            put_task_struct(task);
            return orig_count;
        }

        g_step = 31;
        snprintf(g_last, sizeof(g_last),
                 "scheduled pid=%d comm=%s linker=0x%lx dlopen=0x%lx\n",
                 pid, lcomm, lbase, laddr);
        /* callback owns the task ref and frees ctx */
    }
    return orig_count;
}

static const struct file_operations g_fops = {
    .owner = THIS_MODULE,
    .read  = proc_read,
    .write = proc_write,
};

// function:AdminHook_init — resolves kallsyms, then creates /proc/ah at module load. calls: resolve_kallsyms, proc_create.
static int __init AdminHook_init(void) {
    int ret = resolve_kallsyms();
    if (ret < 0) {
        pr_err("AdminHook: resolve_kallsyms failed (%d)\n", ret);
        return -EINVAL;
    }
    g_proc = proc_create(PROC_NAME, 0666, NULL, &g_fops);
    if (!g_proc) {
        pr_err("AdminHook: proc_create failed\n");
        return -ENOMEM;
    }
    pr_info("AdminHook: loaded (stage 2), /proc/%s created\n", PROC_NAME);
    return 0;
}

// function:AdminHook_exit — removes /proc/ah at module unload. calls: remove_proc_entry.
static void __exit AdminHook_exit(void) {
    if (g_proc) remove_proc_entry(PROC_NAME, NULL);
    pr_info("AdminHook: unloaded\n");
}

module_init(AdminHook_init);
module_exit(AdminHook_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("on-demand shared library injector into running processes");