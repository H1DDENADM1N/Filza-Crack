// filzacrackctl - Filza-Crack (iOS 27 / roothide) control helper
//
// On-disk companion to the Filza-Crack tweak. On iDroid (roothide VM) ellekit
// does not inject every target, so the same five prologue patches are also
// applied to the Filza binary on disk; the tweak patched the identical bytes
// in memory when injection does work.
//
// usage: filzacrackctl status [path]   show state of the five check functions
//        filzacrackctl patch  [path]   back up Filza, patch the binary on disk
//        filzacrackctl restore [path]  restore Filza from the backup
//        filzacrackctl prefs           seed SerialNumber/SerialNumber-Sig (mobile)
//
// Build: arm64e Mach-O, links libSystem + CoreFoundation, ad-hoc signed with
// platform-application + no-sandbox entitlements.

typedef unsigned long ulong;

// ---- libSystem ----
extern int printf(const char *fmt, ...);
extern int snprintf(char *buf, ulong n, const char *fmt, ...);
extern int open(const char *path, int flags, ...);
extern long read(int fd, void *buf, ulong n);
extern long write(int fd, const void *buf, ulong n);
extern long pread(int fd, void *buf, ulong n, long long off);
extern long pwrite(int fd, const void *buf, ulong n, long long off);
extern long long lseek(int fd, long long off, int whence);
extern int close(int fd);
extern int access(const char *path, int mode);
extern int unlink(const char *path);
extern void *malloc(ulong n);
extern void free(void *p);
extern char *getenv(const char *name);
extern ulong strlen(const char *s);
extern int strcmp(const char *a, const char *b);
extern int strncmp(const char *a, const char *b, ulong n);
extern void *opendir(const char *path);
extern void *readdir(void *dir);
extern int closedir(void *dir);
extern int fork(void);
extern int waitpid(int pid, int *st, int opt);
extern int setgid(unsigned int g);
extern int setuid(unsigned int u);
extern void _exit(int code);

// ---- CoreFoundation (used only in the forked mobile worker) ----
extern const void *CFStringCreateWithCString(const void *alloc, const char *cStr, unsigned int encoding);
extern void CFRelease(const void *cf);
extern const void *CFPreferencesCopyAppValue(const void *key, const void *appID);
extern void CFPreferencesSetAppValue(const void *key, const void *value, const void *appID);
extern int CFPreferencesAppSynchronize(const void *appID);

#define CF_UTF8 0x08000100u
#define MOBILE_UID 501u
#define SERIAL_NUMBER "FZCRACK0000000"
#define SERIAL_SIG "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="

#define OFF_BASE 0x100000000ULL
#define MAX_PATCH 5

static const unsigned long long kOff[MAX_PATCH] = { 0xcc11c, 0xcc450, 0xcc72c, 0xcc8ec, 0xcc980 };
static const unsigned int kOrig[MAX_PATCH][2] = {
    { 0xd101c3ff, 0xa9016ffc },
    { 0xd101c3ff, 0xa9016ffc },
    { 0xa9ba6ffc, 0xa90167fa },
    { 0xd2800008, 0x90005509 },
    { 0xd106c3ff, 0xa9156ffc },
};
static const unsigned int kPatch[MAX_PATCH][2] = {
    { 0x52800000, 0xd65f03c0 },
    { 0x52800000, 0xd65f03c0 },
    { 0x52800000, 0xd65f03c0 },
    { 0x52800000, 0xd65f03c0 },
    { 0x52800020, 0xd65f03c0 },
};
static const char *kName[MAX_PATCH] = {
    "_HKJ8782637655111", "_LMJ8236722556444", "_TUZ8266256544416",
    "_ZTL7624417887", "__uxvkppt_",
};

// 0 = unknown, 1 = original, 2 = patched
static int state_fd(int fd, int i, unsigned long long base_off) {
    unsigned int w[2] = { 0, 0 };
    if (pread(fd, w, 8, (long long)(base_off + kOff[i])) != 8) return 0;
    if (w[0] == kOrig[i][0] && w[1] == kOrig[i][1]) return 1;
    if (w[0] == kPatch[i][0] && w[1] == kPatch[i][1]) return 2;
    return 0;
}

static int check_header_fd(int fd) {
    unsigned int hdr[8];
    if (pread(fd, hdr, 32, 0) != 32) return 0;
    if (hdr[0] != 0xfeedfacf) return 0;
    if (hdr[1] != 0x100000c) return 0; // CPU_TYPE_ARM64
    return 1;
}

static int copy_file(const char *src, const char *dst) {
    int in = open(src, 0);
    int out;
    char *buf;
    long n;
    if (in < 0) return -1;
    unlink(dst);
    out = open(dst, 0x601 /* O_WRONLY|O_CREAT|O_TRUNC */, 0755);
    if (out < 0) { close(in); return -1; }
    buf = (char *)malloc(1 << 20);
    if (!buf) { close(in); close(out); return -1; }
    while ((n = read(in, buf, 1 << 20)) > 0) {
        long off = 0;
        while (off < n) {
            long w = write(out, buf + off, (ulong)(n - off));
            if (w <= 0) { free(buf); close(in); close(out); return -1; }
            off += w;
        }
    }
    free(buf);
    close(in);
    close(out);
    return n < 0 ? -1 : 0;
}

static int find_bin(char *out, ulong n) {
    const char *env = getenv("FILZA_BIN");
    const char *cand[3];
    int i;
    void *dir;
    unsigned char *ent;
    static const char *bases[2] = {
        "/private/var/containers/Bundle/Application",
        "/var/containers/Bundle/Application",
    };
    if (env && access(env, 0) == 0) { snprintf(out, n, "%s", env); return 0; }
    cand[0] = "/Applications/Filza.app/Filza";
    cand[1] = "/private/var/containers/Bundle/Application/.jbroot/Applications/Filza.app/Filza";
    cand[2] = 0;
    for (i = 0; cand[i]; i++) {
        if (access(cand[i], 0) == 0) { snprintf(out, n, "%s", cand[i]); return 0; }
    }
    for (i = 0; i < 2; i++) {
        dir = opendir(bases[i]);
        if (!dir) continue;
        while ((ent = (unsigned char *)readdir(dir)) != 0) {
            const char *name = (const char *)(ent + 21);
            if (strncmp(name, ".jbroot-", 8) == 0) {
                snprintf(out, n, "%s/%s/Applications/Filza.app/Filza", bases[i], name);
                if (access(out, 0) == 0) { closedir(dir); return 0; }
            }
        }
        closedir(dir);
    }
    return -1;
}

static int report(const char *bin, int fd, int *all_orig, int *all_patched, unsigned long long *base_off) {
    int i, cnt[3] = { 0, 0, 0 };
    unsigned long long off = 0;
    *all_orig = 0; *all_patched = 0; *base_off = 0;
    if (!check_header_fd(fd)) { printf("%s: not an arm64 Mach-O\n", bin); return -1; }
    // file offset == virtual address - 0x100000000 (__TEXT fileoff is 0)
    for (i = 0; i < MAX_PATCH; i++) {
        int s = state_fd(fd, i, off);
        cnt[s]++;
        printf("  %-20s %s\n", kName[i], s == 1 ? "original" : s == 2 ? "patched" : "unknown");
    }
    *base_off = off;
    *all_orig = (cnt[1] == MAX_PATCH);
    *all_patched = (cnt[2] == MAX_PATCH);
    return cnt[0] == 0 ? 0 : -1;
}

static int cmd_status(const char *arg) {
    char bin[512];
    int fd, ao = 0, ap = 0;
    unsigned long long bo = 0;
    const char *path = arg;
    if (!path) {
        if (find_bin(bin, sizeof(bin)) != 0) { printf("Filza binary not found\n"); return 1; }
        path = bin;
    }
    printf("Filza: %s\n", path);
    fd = open(path, 0);
    if (fd < 0) { printf("cannot open %s\n", path); return 1; }
    report(path, fd, &ao, &ap, &bo);
    close(fd);
    printf("overall: %s\n", ap ? "PATCHED (activation bypass active)" : ao ? "ORIGINAL (not patched)" : "UNKNOWN/MIXED");
    return (ao || ap) ? 0 : 1;
}

static int verify_fd_all(int fd, int want) {
    int i;
    for (i = 0; i < MAX_PATCH; i++) if (state_fd(fd, i, 0) != want) return 0;
    return 1;
}

static int cmd_patch(const char *arg) {
    char bin[512], bak[600];
    int fd, i, ao = 0, ap = 0;
    unsigned long long bo = 0;
    const char *path = arg;
    if (!path) {
        if (find_bin(bin, sizeof(bin)) != 0) { printf("Filza binary not found\n"); return 1; }
        path = bin;
    }
    snprintf(bak, sizeof(bak), "%s.filzacrack.bak", path);
    fd = open(path, 0x2 /* O_RDWR */);
    if (fd < 0) { printf("cannot open %s for writing\n", path); return 1; }
    report(path, fd, &ao, &ap, &bo);
    if (ap) { printf("already patched, nothing to do\n"); close(fd); return 0; }
    if (!ao) { printf("refusing to patch: prologue bytes do not match Filza 5.0.1-8\n"); close(fd); return 1; }
    close(fd);
    if (access(bak, 0) == 0) {
        int bfd = open(bak, 0);
        if (bfd < 0 || !check_header_fd(bfd) || !verify_fd_all(bfd, 1)) {
            printf("existing backup %s is not a pristine Filza binary, abort\n", bak);
            if (bfd >= 0) close(bfd);
            return 1;
        }
        close(bfd);
        printf("using existing backup %s\n", bak);
    } else {
        if (copy_file(path, bak) != 0) { printf("failed to create backup %s\n", bak); return 1; }
        printf("backup created: %s\n", bak);
    }
    fd = open(path, 0x2);
    if (fd < 0) { printf("cannot reopen %s\n", path); return 1; }
    for (i = 0; i < MAX_PATCH; i++) {
        if (state_fd(fd, i, 0) != 1) continue;
        if (pwrite(fd, kPatch[i], 8, (long long)kOff[i]) != 8 || state_fd(fd, i, 0) != 2) {
            printf("write failed for %s (offset 0x%llx)\n", kName[i], kOff[i]);
            close(fd);
            return 1;
        }
        printf("patched %s @0x%llx\n", kName[i], OFF_BASE + kOff[i]);
    }
    close(fd);
    fd = open(path, 0);
    if (fd >= 0) {
        int v = verify_fd_all(fd, 2);
        close(fd);
        if (!v) { printf("verification failed after patch\n"); return 1; }
    }
    printf("Filza-Crack on-disk patch applied to %s\n", path);
    return 0;
}

static int cmd_restore(const char *arg) {
    char bin[512], bak[600];
    int fd, bfd;
    const char *path = arg;
    if (!path) {
        if (find_bin(bin, sizeof(bin)) != 0) { printf("Filza binary not found\n"); return 1; }
        path = bin;
    }
    snprintf(bak, sizeof(bak), "%s.filzacrack.bak", path);
    bfd = open(bak, 0);
    if (bfd < 0) { printf("no backup at %s (nothing to restore)\n", bak); return 0; }
    if (!check_header_fd(bfd) || !verify_fd_all(bfd, 1)) {
        printf("backup %s failed validation, not restoring\n", bak);
        close(bfd);
        return 1;
    }
    close(bfd);
    if (copy_file(bak, path) != 0) { printf("failed to restore %s from %s\n", path, bak); return 1; }
    fd = open(path, 0);
    if (fd < 0 || !verify_fd_all(fd, 1)) {
        printf("restore verification failed\n");
        if (fd >= 0) close(fd);
        return 1;
    }
    close(fd);
    unlink(bak);
    printf("restored original Filza binary from backup\n");
    return 0;
}

static void prefs_worker(void) {
    const void *domain = CFStringCreateWithCString(0, "com.tigisoftware.Filza", CF_UTF8);
    const void *k_serial = CFStringCreateWithCString(0, "SerialNumber", CF_UTF8);
    const void *k_sig = CFStringCreateWithCString(0, "SerialNumber-Sig", CF_UTF8);
    const void *v_serial, *v_sig;
    const void *existing;
    if (!domain || !k_serial || !k_sig) _exit(2);
    existing = CFPreferencesCopyAppValue(k_serial, domain);
    if (existing) { CFRelease(existing); _exit(0); }
    v_serial = CFStringCreateWithCString(0, SERIAL_NUMBER, CF_UTF8);
    v_sig = CFStringCreateWithCString(0, SERIAL_SIG, CF_UTF8);
    if (!v_serial || !v_sig) _exit(3);
    CFPreferencesSetAppValue(k_serial, v_serial, domain);
    CFPreferencesSetAppValue(k_sig, v_sig, domain);
    CFPreferencesAppSynchronize(domain);
    _exit(0);
}

static int cmd_prefs(void) {
    int p, st = 0;
    p = fork();
    if (p == 0) {
        setgid(MOBILE_UID);
        setuid(MOBILE_UID);
        prefs_worker();
    }
    if (p < 0) { printf("fork failed\n"); return 1; }
    waitpid(p, &st, 0);
    printf("prefs seeding worker exited status=%d\n", st);
    return 0;
}

static void usage(void) {
    printf("usage: filzacrackctl <status|patch|restore|prefs> [Filza path]\n");
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(); return 1; }
    if (strcmp(argv[1], "status") == 0) return cmd_status(argc > 2 ? argv[2] : 0);
    if (strcmp(argv[1], "patch") == 0) return cmd_patch(argc > 2 ? argv[2] : 0);
    if (strcmp(argv[1], "restore") == 0) return cmd_restore(argc > 2 ? argv[2] : 0);
    if (strcmp(argv[1], "prefs") == 0) return cmd_prefs();
    usage();
    return 1;
}