// Linux crash capture shared by the GUI and CLI. Keep symbol lookup, Qt and
// allocation out of the signal path. Only retain offsets in executable code.
#define _GNU_SOURCE
#include "crash.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <link.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

static char path[PATH_MAX];
static int state_directory(void);
static atomic_flag recorded = ATOMIC_FLAG_INIT;
static uintptr_t base, text_begin, text_end;
static char identity[256], build_id[65] = "unknown";
static size_t identity_size;
static pid_t owner;

static int executable(struct dl_phdr_info *info, size_t size, void *unused) {
    (void)size;
    (void)unused;
    // The main program is first in dl_iterate_phdr.
    base = info->dlpi_addr;
    for (unsigned i = 0; i < info->dlpi_phnum; ++i) {
        const ElfW(Phdr) *p = info->dlpi_phdr + i;
        if (p->p_type == PT_LOAD && (p->p_flags & PF_X)) {
            text_begin = base + p->p_vaddr;
            text_end = text_begin + p->p_memsz;
        }
        if (p->p_type != PT_NOTE)
            continue;
        const unsigned char *cursor = (const unsigned char *)(base + p->p_vaddr);
        const unsigned char *end = cursor + p->p_filesz;
        while ((size_t)(end - cursor) >= sizeof(ElfW(Nhdr))) {
            const ElfW(Nhdr) *n = (const ElfW(Nhdr) *)cursor;
            cursor += sizeof(*n);
            size_t names = (n->n_namesz + 3UL) & ~3UL;
            size_t desc = (n->n_descsz + 3UL) & ~3UL;
            if (names + desc > (size_t)(end - cursor))
                break;
            if (n->n_type == NT_GNU_BUILD_ID && n->n_namesz == 4 && !memcmp(cursor, "GNU", 4) && desc <= 32) {
                for (unsigned j = 0; j < n->n_descsz; ++j)
                    snprintf(build_id + j * 2, 3, "%02x", cursor[names + j]);
            }
            cursor += names + desc;
        }
    }
    return 1;
}

// No printf, heap, locks or stack unwinding in a fatal signal handler.
static char *number(char *out, uint64_t value, unsigned radix) {
    char digits[24];
    unsigned count = 0;
    do {
        digits[count++] = "0123456789abcdef"[value % radix];
        value /= radix;
    } while (value);
    while (count)
        *out++ = digits[--count];
    return out;
}

static void record(int sig, uintptr_t pc, const char *file, unsigned line) {
    if (!path[0] || getpid() != owner || atomic_flag_test_and_set(&recorded))
        return;
    struct timespec now;
    if (clock_gettime(CLOCK_REALTIME, &now))
        return;
    char name[80], data[640];
    char *p = number(name, now.tv_sec, 10);
    *p++ = '-';
    p = number(p, now.tv_nsec, 10);
    *p++ = '-';
    p = number(p, owner, 10);
    memcpy(p, ".pending", 9);
    int directory = state_directory();
    if (directory < 0)
        return;
    int fd = openat(directory, name, O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) {
        close(directory);
        return;
    }
    memcpy(data, identity, identity_size);
    p = number(data + identity_size, now.tv_sec, 10);
    *p++ = ' ';
    p = number(p, sig, 10);
    *p++ = ' ';
    p = number(p, pc >= text_begin && pc < text_end ? pc - base : 0, 16);
    *p++ = ' ';
    p = number(p, line, 10);
    *p++ = ' ';
    for (unsigned i = 0; i < 240 && file[i]; ++i)
        *p++ = file[i];
    *p++ = '\n';
    if (write(fd, data, p - data) != p - data)
        unlinkat(directory, name, 0);
    close(fd);
    close(directory);
}

static void fatal(int sig, siginfo_t *info, void *context) {
    // Suppress Linux core collection for this terminating process only.
    syscall(SYS_prctl, PR_SET_DUMPABLE, 0L, 0L, 0L, 0L);
    uintptr_t pc = 0;
    if (info->si_code > 0) {
#if defined(__x86_64__)
        pc = ((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
#elif defined(__aarch64__)
        pc = ((ucontext_t *)context)->uc_mcontext.pc;
#else
        (void)context;
#endif
    }
    record(sig, pc, "-", 0);
    // SA_RESETHAND restored the default disposition. Deliver on this thread.
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, sig);
    sigprocmask(SIG_UNBLOCK, &set, NULL);
    raise(sig);
    _exit(128 + sig);
}

static void prepare_path(void) {
    const char *state = getenv("XDG_STATE_HOME");
    const char *home = getenv("HOME");
    int len;
    if (state && *state == '/')
        len = snprintf(path, sizeof(path), "%s/rustaaja/crashes", state);
    else if (home && *home == '/')
        len = snprintf(path, sizeof(path), "%s/.local/state/rustaaja/crashes", home);
    else
        return;
    if (len < 0 || (size_t)len >= sizeof(path))
        path[0] = 0;
}

// Only the first crash writer reaches this function after installation.
// Successful CLI operations must leave the user's state tree untouched.
static int state_directory(void) {
    for (char *p = path + 1;; ++p) {
        if (*p && *p != '/')
            continue;
        char saved = *p;
        *p = 0;
        int result = mkdir(path, 0700);
        *p = saved;
        if (result && errno != EEXIST)
            return -1;
        if (!saved)
            break;
    }
    int fd = open(path, O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_RDONLY);
    struct stat s;
    if (fd >= 0 && (fstat(fd, &s) || s.st_uid != geteuid() || (s.st_mode & 077))) {
        close(fd);
        return -1;
    }
    return fd;
}

void crash_install(const char *version, const char *revision, const char *qt) {
    owner = getpid();
    dl_iterate_phdr(executable, NULL);
    struct utsname os;
    unsigned major = 0, minor = 0, patch = 0;
    if (!uname(&os))
        sscanf(os.release, "%u.%u.%u", &major, &minor, &patch);
    int n = snprintf(identity, sizeof(identity), "R1 %s %.32s %.40s %s %.24s %u.%u.%u ", qt ? "GUI" : "CLI",
                     version, revision, build_id, qt ? qt : "-", major, minor, patch);
    if (n > 0 && (size_t)n < sizeof(identity)) {
        identity_size = n;
        prepare_path();
        if (qt && path[0]) {
            int fd = state_directory();
            if (fd >= 0)
                close(fd);
        }
    }
    // Preserve the alternate stack provided by the Rust runtime. Give the
    // GUI main thread its own for faults near the end of the normal stack.
    static unsigned char emergency[65536];
    stack_t stack;
    if (!sigaltstack(NULL, &stack) && (stack.ss_flags & SS_DISABLE)) {
        stack = (stack_t){.ss_sp = emergency, .ss_size = sizeof(emergency)};
        sigaltstack(&stack, NULL);
    }
    struct sigaction action = {0};
    action.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK;
    action.sa_sigaction = fatal;
    sigfillset(&action.sa_mask);
    const int fatal_signals[] = {SIGABRT, SIGSEGV, SIGILL, SIGBUS, SIGFPE};
    for (unsigned i = 0; i < sizeof(fatal_signals) / sizeof(*fatal_signals); ++i)
        sigaction(fatal_signals[i], &action, NULL);
}

void crash_panic(const char *file, unsigned line) { record(0, 0, file, line); }
