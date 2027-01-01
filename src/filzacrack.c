// Filza-Crack (iOS 27 / roothide) - Filza 5.0.1 activation bypass tweak
//
// Injected by ellekit into com.tigisoftware.Filza (arm64 binary). On load it
// patches the in-memory prologues of the five obfuscated license-check
// functions of Filza 5.0.1-8 (SHA256 71F8BE1E...C860339):
//
//   _HKJ8782637655111 @ 0x1000cc11c -> mov w0,#0; ret   (serial part 1: valid=0)
//   _LMJ8236722556444 @ 0x1000cc450 -> mov w0,#0; ret   (serial part 2: valid=0)
//   _TUZ8266256544416 @ 0x1000cc72c -> mov w0,#0; ret   (serial part 3: valid=0)
//   _ZTL7624417887    @ 0x1000cc8ec -> mov w0,#0; ret   (combined check: 0=ok)
//   __uxvkppt_        @ 0x1000cc980 -> mov w0,#1; ret   (RSA-sig check: 1=ok)
//
// It also seeds SerialNumber/SerialNumber-Sig (only when absent) so the
// license UI shows a serial; the patched checks no longer depend on it.
//
// Build: arm64 Mach-O dylib, ad-hoc signed, links libSystem + CoreFoundation.
// No SDK headers are used: all prototypes are declared locally (see build.sh).

typedef unsigned long ulong;
typedef unsigned int uint;

struct mach_header_64 {
    unsigned int magic;
    int cputype;
    int cpusubtype;
    unsigned int filetype;
    unsigned int ncmds;
    unsigned int sizeofcmds;
    unsigned int flags;
    unsigned int reserved;
};

// ---- libSystem ----
extern const void *_dyld_get_image_header(unsigned int index);
extern unsigned int _dyld_image_count(void);
extern const char *_dyld_get_image_name(unsigned int index);
extern int strcmp(const char *a, const char *b);
extern int getpid(void);
extern char *getenv(const char *name);
extern ulong strlen(const char *s);
extern int memcmp(const void *a, const void *b, ulong n);
extern int snprintf(char *buf, ulong n, const char *fmt, ...);
extern int open(const char *path, int flags, ...);
extern long write(int fd, const void *buf, ulong n);
extern int close(int fd);
extern int unlink(const char *path);
extern void sys_icache_invalidate(void *start, ulong len);
extern int vm_protect(unsigned int target_task, unsigned long long address, unsigned long long size, int set_maximum, unsigned int new_protection);
extern ulong vm_page_size;
extern unsigned int mach_task_self_;

// ---- CoreFoundation ----
extern const void *CFStringCreateWithCString(const void *alloc, const char *cStr, unsigned int encoding);
extern void CFRelease(const void *cf);
extern const void *CFPreferencesCopyAppValue(const void *key, const void *appID);
extern void CFPreferencesSetAppValue(const void *key, const void *value, const void *appID);
extern int CFPreferencesAppSynchronize(const void *appID);

#define CF_UTF8 0x08000100u
#define MH_MAGIC_64 0xfeedfacf
#define CPU_TYPE_ARM64 0x100000c
#define PREF_DOMAIN "com.tigisoftware.Filza"
#define SERIAL_NUMBER "FZCRACK0000000"
#define SERIAL_SIG "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="

struct fz_patch {
    ulong file_off;        // offset from image base 0x100000000
    unsigned int orig[2];  // expected original prologue
    unsigned int repl[2];  // replacement prologue
    const char *name;
};

// Expected prologue bytes / replacements (little-endian arm64 instructions).
static const struct fz_patch kPatches[] = {
    { 0xcc11c, { 0xd101c3ff, 0xa9016ffc }, { 0x52800000, 0xd65f03c0 }, "_HKJ8782637655111" },
    { 0xcc450, { 0xd101c3ff, 0xa9016ffc }, { 0x52800000, 0xd65f03c0 }, "_LMJ8236722556444" },
    { 0xcc72c, { 0xa9ba6ffc, 0xa90167fa }, { 0x52800000, 0xd65f03c0 }, "_TUZ8266256544416" },
    { 0xcc8ec, { 0xd2800008, 0x90005509 }, { 0x52800000, 0xd65f03c0 }, "_ZTL7624417887" },
    { 0xcc980, { 0xd106c3ff, 0xa9156ffc }, { 0x52800020, 0xd65f03c0 }, "__uxvkppt_" },
};

static void write_log(const char *msg) {
    char path[512];
    const char *home = getenv("HOME");
    int fd;
    if (!home) return;
    snprintf(path, sizeof(path), "%s/filzacrack.log", home);
    fd = open(path, 0x601 /* O_WRONLY|O_CREAT|O_TRUNC */, 0644);
    if (fd >= 0) {
        write(fd, msg, strlen(msg));
        close(fd);
    }
}

static int patch_one(unsigned long addr, const struct fz_patch *p, char *log, int *np, ulong logsz) {
    volatile unsigned int *insn = (volatile unsigned int *)addr;
    unsigned int w0 = insn[0], w1 = insn[1];
    ulong page;
    int kr;

    if (w0 == p->repl[0] && w1 == p->repl[1]) {
        *np += snprintf(log + *np, logsz - *np, "  %s @%p already\n", p->name, (void *)addr);
        return 1;
    }
    if (w0 != p->orig[0] || w1 != p->orig[1]) {
        *np += snprintf(log + *np, logsz - *np, "  %s @%p mismatch (%08x %08x)\n", p->name, (void *)addr, w0, w1);
        return 0;
    }
    page = addr & ~(vm_page_size - 1);
    // VM_PROT_COPY lets the write succeed on code-signed read-execute __TEXT pages.
    kr = vm_protect(mach_task_self_, page, vm_page_size, 0, 1 | 2 | 0x10);
    if (kr != 0) {
        *np += snprintf(log + *np, logsz - *np, "  %s vm_protect failed kr=%d\n", p->name, kr);
        return 0;
    }
    insn[0] = p->repl[0];
    insn[1] = p->repl[1];
    sys_icache_invalidate((void *)addr, 8);
    vm_protect(mach_task_self_, page, vm_page_size, 0, 1 | 4);
    *np += snprintf(log + *np, logsz - *np, "  %s @%p patched\n", p->name, (void *)addr);
    return 1;
}

static void seed_prefs(char *log, int *np, ulong logsz) {
    const void *domain = CFStringCreateWithCString(0, PREF_DOMAIN, CF_UTF8);
    const void *k_serial = CFStringCreateWithCString(0, "SerialNumber", CF_UTF8);
    const void *k_sig = CFStringCreateWithCString(0, "SerialNumber-Sig", CF_UTF8);
    const void *existing;
    if (!domain || !k_serial || !k_sig) {
        *np += snprintf(log + *np, logsz - *np, "prefs: CFString alloc failed\n");
        return;
    }
    existing = CFPreferencesCopyAppValue(k_serial, domain);
    if (existing) {
        CFRelease(existing);
        *np += snprintf(log + *np, logsz - *np, "prefs: SerialNumber already present, not touched\n");
    } else {
        const void *v_serial = CFStringCreateWithCString(0, SERIAL_NUMBER, CF_UTF8);
        const void *v_sig = CFStringCreateWithCString(0, SERIAL_SIG, CF_UTF8);
        if (v_serial && v_sig) {
            CFPreferencesSetAppValue(k_serial, v_serial, domain);
            CFPreferencesSetAppValue(k_sig, v_sig, domain);
            CFPreferencesAppSynchronize(domain);
            *np += snprintf(log + *np, logsz - *np, "prefs: seeded SerialNumber + SerialNumber-Sig\n");
        } else {
            *np += snprintf(log + *np, logsz - *np, "prefs: value alloc failed\n");
        }
        if (v_serial) CFRelease(v_serial);
        if (v_sig) CFRelease(v_sig);
    }
    CFRelease(k_sig);
    CFRelease(k_serial);
    CFRelease(domain);
}

// Locate the Filza main image among all loaded images; image 0 is not
// guaranteed to be the executable on every dyld version.
static const struct mach_header_64 *find_filza_image(const char **out_name) {
    unsigned int n = _dyld_image_count(), i;
    for (i = 0; i < n; i++) {
        const char *name = _dyld_get_image_name(i);
        const char *base = name;
        const char *p;
        if (!name) continue;
        for (p = name; *p; p++) if (*p == '/') base = p + 1;
        if (strcmp(base, "Filza") == 0) {
            if (out_name) *out_name = name;
            return (const struct mach_header_64 *)_dyld_get_image_header(i);
        }
    }
    return 0;
}

__attribute__((constructor))
static void filzacrack_init(void) {
    char log[2048];
    int n = 0;
    const char *img_name = 0;
    const struct mach_header_64 *hdr = find_filza_image(&img_name);
    const char *img0 = _dyld_get_image_name(0);
    ulong i, ok = 0;

    n += snprintf(log + n, sizeof(log) - n, "Filza-Crack init pid=%d\n", getpid());
    n += snprintf(log + n, sizeof(log) - n, "image0=%s\n", img0 ? img0 : "(null)");
    n += snprintf(log + n, sizeof(log) - n, "filza_image=%s hdr=%p\n", img_name ? img_name : "(not found)", (const void *)hdr);
    if (!hdr || hdr->magic != MH_MAGIC_64 || hdr->cputype != CPU_TYPE_ARM64 || (ulong)hdr < 0x100000000UL) {
        n += snprintf(log + n, sizeof(log) - n, "unexpected main image, abort\n");
        write_log(log);
        return;
    }
    n += snprintf(log + n, sizeof(log) - n, "slide=0x%lx\n", (ulong)hdr - 0x100000000UL);
    for (i = 0; i < sizeof(kPatches) / sizeof(kPatches[0]); i++) {
        ulong addr = (ulong)hdr + kPatches[i].file_off;
        ok += (ulong)patch_one(addr, &kPatches[i], log, &n, sizeof(log));
    }
    n += snprintf(log + n, sizeof(log) - n, "patched %lu/%lu\n", ok, (ulong)(sizeof(kPatches) / sizeof(kPatches[0])));
    if (ok == (ulong)(sizeof(kPatches) / sizeof(kPatches[0]))) seed_prefs(log, &n, sizeof(log));
    write_log(log);
}