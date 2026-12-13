// ConPass.c — AdminHook payload for zygote64 (Android 13 / aarch64).
// Hooks libandroid_runtime.so's GOT slot for selinux_android_setcontext.
// On app spawn, checks /data/admin/Domains/SeContext.list for "<pkg> <context>".
// If found, bypasses seapp/mac checks and sets custom context via selinux_android_setcon.
// If file missing, access denied, or no match, falls back to original setcontext.
// Sub-processes matching "<pkg>:*" inherit the same custom context.
// Closes list file immediately to leave zero persistent FDs in zygote child.
// Logs activity to /data/local/tmp/conpass.txt (open+write+close).
// Compile: aarch64-linux-android29-clang -shared -fPIC -O2 -Wall ConPass.c -o ConPass.so

#define _GNU_SOURCE
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#define LIST_PATH       "/data/admin/Domains/SeContext.list"
#define TARGET_LIB_SUF  "/libandroid_runtime.so"
#define TARGET_LIB_NAME "libandroid_runtime.so"
#define TARGET_SYM      "selinux_android_setcontext"
#define LOG_PATH        "/data/local/tmp/conpass.txt"

typedef int (*setcontext_fn_t)(uid_t uid, bool isSystemServer, const char *seinfo, const char *pkgname);
typedef int (*android_setcon_fn_t)(const char *con);
typedef int (*setcon_fn_t)(const char *con);
typedef int (*sysprop_init_fn_t)(void);

static setcontext_fn_t     g_orig_setcontext = NULL;
static android_setcon_fn_t g_android_setcon  = NULL;
static setcon_fn_t         g_setcon          = NULL;
static sysprop_init_fn_t   g_sysprop_init    = NULL;

// function:logline — appends formatted line to LOG_PATH and closes fd immediately. calls: open, vsnprintf, write, close.
static void logline(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    int n;
    int fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
        write(fd, buf, (size_t)n);
    }
    close(fd);
}

// function:apply_target_con — sets process SELinux context via selinux_android_setcon or setcon fallback. calls: g_android_setcon, g_setcon, g_sysprop_init.
static int apply_target_con(const char *con) {
    if (g_android_setcon) return g_android_setcon(con);
    if (g_setcon) {
        int rc = g_setcon(con);
        if (rc == 0 && g_sysprop_init) g_sysprop_init();
        return rc;
    }
    return -1;
}

// function:is_pkg_match — checks if target matches candidate or sub-process candidate:name. calls: strlen, strcmp, strncmp.
static bool is_pkg_match(const char *target, const char *cand) {
    size_t len;
    if (!target || !cand) return false;
    if (strcmp(target, cand) == 0) return true;
    len = strlen(cand);
    return strncmp(target, cand, len) == 0 && target[len] == ':';
}

// function:lookup_custom_context — scans SeContext.list for package match and copies context. calls: fopen, fgets, sscanf, is_pkg_match, strncpy, fclose.
static bool lookup_custom_context(const char *pkgname, char *out_con, size_t out_con_sz) {
    FILE *f;
    char line[256];
    if (!pkgname || !out_con || out_con_sz == 0) return false;
    f = fopen(LIST_PATH, "r");
    if (!f) return false;
    while (fgets(line, sizeof(line), f)) {
        char cand_pkg[128];
        char cand_con[128];
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (sscanf(line, "%127s %127s", cand_pkg, cand_con) != 2) continue;
        if (is_pkg_match(pkgname, cand_pkg)) {
            strncpy(out_con, cand_con, out_con_sz - 1);
            out_con[out_con_sz - 1] = '\0';
            fclose(f);
            return true;
        }
    }
    fclose(f);
    return false;
}

// function:hook_selinux_android_setcontext — checks list for custom context or calls original. calls: lookup_custom_context, apply_target_con, logline, g_orig_setcontext.
static int hook_selinux_android_setcontext(uid_t uid, bool isSystemServer, const char *seinfo, const char *pkgname) {
    if (!isSystemServer && pkgname) {
        char custom_con[128];
        if (lookup_custom_context(pkgname, custom_con, sizeof(custom_con))) {
            int rc = apply_target_con(custom_con);
            if (rc == 0) {
                logline("[ConPass] forced %s for %s (uid=%u)\n", custom_con, pkgname, (unsigned)uid);
                return 0;
            }
            logline("[ConPass] apply_target_con failed rc=%d for %s, fallback\n", rc, pkgname);
        }
    }
    return g_orig_setcontext(uid, isSystemServer, seinfo, pkgname);
}

// function:ends_with — returns true if string s ends with suffix suf. calls: strlen, strcmp.
static bool ends_with(const char *s, const char *suf) {
    size_t ls, lq;
    if (!s || !suf) return false;
    ls = strlen(s);
    lq = strlen(suf);
    if (ls < lq) return false;
    return strcmp(s + ls - lq, suf) == 0;
}

// function:get_page_prot — reads /proc/self/maps to return current PROT_* flags for page_addr. calls: fopen, fgets, sscanf, fclose.
static int get_page_prot(uintptr_t page_addr) {
    FILE *f = fopen("/proc/self/maps", "r");
    char line[512];
    int prot = -1;
    if (!f) return -1;
    while (fgets(line, sizeof(line), f)) {
        unsigned long s = 0, e = 0;
        char perms[8] = {0};
        if (sscanf(line, "%lx-%lx %7s", &s, &e, perms) == 3) {
            if (page_addr >= s && page_addr < e) {
                prot = 0;
                if (perms[0] == 'r') prot |= PROT_READ;
                if (perms[1] == 'w') prot |= PROT_WRITE;
                if (perms[2] == 'x') prot |= PROT_EXEC;
                break;
            }
        }
    }
    fclose(f);
    return prot;
}

// function:patch_got_slot — makes GOT page writable, swaps slot atomically, restores page flags. calls: sysconf, get_page_prot, mprotect, __atomic_store_n.
static bool patch_got_slot(void **slot, void *hook_fn, void **orig_out) {
    long psz = sysconf(_SC_PAGESIZE);
    uintptr_t pmask = (psz > 0) ? ((uintptr_t)psz - 1) : 0xFFFUL;
    uintptr_t page = (uintptr_t)slot & ~pmask;
    int old_prot;
    if (*slot == hook_fn) return false;
    old_prot = get_page_prot(page);
    if (old_prot < 0) return false;
    if (!(old_prot & PROT_WRITE)) {
        if (mprotect((void *)page, (size_t)(pmask + 1), old_prot | PROT_WRITE) != 0) return false;
    }
    *orig_out = *slot;
    __atomic_store_n((uintptr_t *)slot, (uintptr_t)hook_fn, __ATOMIC_RELEASE);
    if (!(old_prot & PROT_WRITE)) {
        mprotect((void *)page, (size_t)(pmask + 1), old_prot);
    }
    return true;
}

// function:scan_rela_table — scans Elf64_Rela table for TARGET_SYM and patches its GOT slot. calls: strcmp, patch_got_slot, logline.
static bool scan_rela_table(uintptr_t bias, const Elf64_Rela *rela, size_t sz, const Elf64_Sym *symtab, const char *strtab) {
    size_t count, i;
    if (!rela || sz == 0 || !symtab || !strtab) return false;
    count = sz / sizeof(Elf64_Rela);
    for (i = 0; i < count; i++) {
        uint32_t r_type = (uint32_t)ELF64_R_TYPE(rela[i].r_info);
        uint32_t r_sym  = (uint32_t)ELF64_R_SYM(rela[i].r_info);
        const char *name;
        void **slot;
        void *orig = NULL;
        if (r_sym == 0) continue;
        if (r_type != R_AARCH64_JUMP_SLOT && r_type != R_AARCH64_GLOB_DAT && r_type != R_AARCH64_ABS64) continue;
        name = strtab + symtab[r_sym].st_name;
        if (strcmp(name, TARGET_SYM) != 0) continue;
        slot = (void **)(bias + rela[i].r_offset);
        if (patch_got_slot(slot, (void *)hook_selinux_android_setcontext, &orig)) {
            g_orig_setcontext = (setcontext_fn_t)orig;
            logline("[ConPass] hooked %s slot=%p orig=%p\n", TARGET_SYM, (void *)slot, orig);
            return true;
        }
        logline("[ConPass] patch_got_slot failed at %p\n", (void *)slot);
        return false;
    }
    return false;
}

// function:phdr_cb — dl_iterate_phdr callback finding libandroid_runtime.so GOT tables to hook TARGET_SYM. calls: ends_with, strcmp, scan_rela_table, logline.
static int phdr_cb(struct dl_phdr_info *info, size_t size, void *data) {
    bool *hooked = (bool *)data;
    const Elf64_Phdr *ph;
    const Elf64_Dyn *dyn = NULL;
    const Elf64_Sym *symtab = NULL;
    const char *strtab = NULL;
    const Elf64_Rela *jmprel = NULL, *rela = NULL;
    size_t jmprel_sz = 0, rela_sz = 0;
    Elf64_Xword pltrel = 0;
    Elf64_Half i;
    (void)size;
    if (!info->dlpi_name || (!ends_with(info->dlpi_name, TARGET_LIB_SUF) && strcmp(info->dlpi_name, TARGET_LIB_NAME) != 0)) {
        return 0;
    }
    for (i = 0; i < info->dlpi_phnum; i++) {
        ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_DYNAMIC) {
            dyn = (const Elf64_Dyn *)(info->dlpi_addr + ph->p_vaddr);
            break;
        }
    }
    if (!dyn) {
        logline("[ConPass] PT_DYNAMIC missing in %s\n", info->dlpi_name);
        return 1;
    }
    for (; dyn->d_tag != DT_NULL; dyn++) {
        if (dyn->d_tag == DT_SYMTAB) symtab = (const Elf64_Sym *)(info->dlpi_addr + dyn->d_un.d_ptr);
        else if (dyn->d_tag == DT_STRTAB) strtab = (const char *)(info->dlpi_addr + dyn->d_un.d_ptr);
        else if (dyn->d_tag == DT_JMPREL) jmprel = (const Elf64_Rela *)(info->dlpi_addr + dyn->d_un.d_ptr);
        else if (dyn->d_tag == DT_PLTRELSZ) jmprel_sz = (size_t)dyn->d_un.d_val;
        else if (dyn->d_tag == DT_PLTREL) pltrel = dyn->d_un.d_val;
        else if (dyn->d_tag == DT_RELA) rela = (const Elf64_Rela *)(info->dlpi_addr + dyn->d_un.d_ptr);
        else if (dyn->d_tag == DT_RELASZ) rela_sz = (size_t)dyn->d_un.d_val;
    }
    if ((pltrel == 0 || pltrel == DT_RELA) && scan_rela_table(info->dlpi_addr, jmprel, jmprel_sz, symtab, strtab)) {
        *hooked = true;
    } else if (scan_rela_table(info->dlpi_addr, rela, rela_sz, symtab, strtab)) {
        *hooked = true;
    } else {
        logline("[ConPass] %s not found in GOT/PLT of %s\n", TARGET_SYM, info->dlpi_name);
    }
    return 1;
}

// function:on_load — constructor entry resolving setcon helpers and hooking libandroid_runtime.so. calls: getpid, dlsym, dl_iterate_phdr, logline.
__attribute__((constructor))
static void on_load(void) {
    bool hooked = false;
    if (g_orig_setcontext) return;
    logline("[ConPass] start pid=%d\n", (int)getpid());
    g_android_setcon = (android_setcon_fn_t)dlsym(RTLD_DEFAULT, "selinux_android_setcon");
    g_setcon = (setcon_fn_t)dlsym(RTLD_DEFAULT, "setcon");
    g_sysprop_init = (sysprop_init_fn_t)dlsym(RTLD_DEFAULT, "__system_properties_init");
    if (!g_android_setcon && !g_setcon) {
        logline("[ConPass] missing selinux_android_setcon and setcon\n");
        return;
    }
    dl_iterate_phdr(phdr_cb, &hooked);
    logline("[ConPass] done hooked=%d\n", hooked ? 1 : 0);
}
