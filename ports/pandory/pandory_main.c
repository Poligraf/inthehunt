/* Pandory DX: the program's entry point. The game's own entry (wmain in world_native.c) takes wide-character
 * arguments, as on Windows; this converts the command line and calls it. Also a crash note (playbook 7.5): on a
 * fatal signal the registers and the memory map go to the log, so a crash on the cabinet can be read afterwards
 * (INTHEHUNT_NO_CRASH_NOTE=1 turns it off). */
#define _GNU_SOURCE 1
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>
#include <wchar.h>
#include <windows.h>

extern int wmain(int argc, wchar_t **argv);

static void note(const char *text) { if (write(2, text, strlen(text)) < 0) {} }

static void hex(unsigned long v, char *out)
{
    static const char d[] = "0123456789abcdef";
    out[0] = '0'; out[1] = 'x';
    for (int i = 0; i < (int)(sizeof v * 2); ++i) out[2 + i] = d[(v >> (sizeof v * 8 - 4 - 4 * (unsigned)i)) & 15];
    out[2 + sizeof v * 2] = 0;
}

static void copy_file(const char *path)
{
    char buffer[4096];
    int fd = open(path, 0);
    if (fd < 0) return;
    ssize_t n;
    while ((n = read(fd, buffer, sizeof buffer)) > 0) if (write(2, buffer, (size_t)n) < 0) break;
    close(fd);
}

static void crash(int sig, siginfo_t *info, void *context)
{
    char h[24];
    note("\n=== crash note: signal "); hex((unsigned long)sig, h); note(h);
    note(", fault address "); hex((unsigned long)info->si_addr, h); note(h); note("\n");
#if defined(__arm__)
    ucontext_t *uc = context;
    const struct { const char *name; unsigned long value; } regs[] = {
        {"pc", uc->uc_mcontext.arm_pc}, {"lr", uc->uc_mcontext.arm_lr}, {"sp", uc->uc_mcontext.arm_sp},
        {"fp", uc->uc_mcontext.arm_fp}, {"ip", uc->uc_mcontext.arm_ip}, {"r0", uc->uc_mcontext.arm_r0},
        {"r1", uc->uc_mcontext.arm_r1}, {"r2", uc->uc_mcontext.arm_r2}, {"r3", uc->uc_mcontext.arm_r3},
        {"r4", uc->uc_mcontext.arm_r4}, {"r5", uc->uc_mcontext.arm_r5}, {"r6", uc->uc_mcontext.arm_r6},
        {"r7", uc->uc_mcontext.arm_r7}, {"r8", uc->uc_mcontext.arm_r8}, {"r9", uc->uc_mcontext.arm_r9},
        {"r10", uc->uc_mcontext.arm_r10}};
    for (unsigned i = 0; i < sizeof regs / sizeof regs[0]; ++i) { note(regs[i].name); note(" "); hex(regs[i].value, h); note(h); note("\n"); }
#elif defined(__x86_64__)
    ucontext_t *uc = context;
    note("rip "); hex((unsigned long)uc->uc_mcontext.gregs[REG_RIP], h); note(h); note("\n");
#else
    (void)context;
#endif
    note("--- /proc/self/maps\n"); copy_file("/proc/self/maps");
    note("--- /proc/self/status\n"); copy_file("/proc/self/status");
    note("--- /proc/meminfo\n"); copy_file("/proc/meminfo");
    note("=== end of crash note\n");
    signal(sig, SIG_DFL);
    raise(sig);
}

static void install_crash_note(void)
{
    if (getenv("INTHEHUNT_NO_CRASH_NOTE")) return;
    static char stack[65536];
    stack_t ss = { stack, 0, sizeof stack };
    sigaltstack(&ss, NULL);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
    for (unsigned i = 0; i < sizeof sigs / sizeof sigs[0]; ++i) sigaction(sigs[i], &sa, NULL);
}

#ifdef INTHEHUNT_PGO_GEN
/* Training build (pgo.sh gen): the profile goes under <game folder>/gcov, and a stop signal writes it out before the exit. */
extern void __gcov_dump(void);
static void pgo_stop(int sig) { (void)sig; __gcov_dump(); _exit(0); }
static void pgo_setup(void)
{
    char cwd[400], path[420];
    if (!getcwd(cwd, sizeof cwd)) return;
    snprintf(path, sizeof path, "%s/gcov", cwd);
    setenv("GCOV_PREFIX", path, 1);
    setenv("GCOV_PREFIX_STRIP", "0", 1);
    signal(SIGTERM, pgo_stop);
    signal(SIGINT, pgo_stop);
}
#endif

int main(int argc, char **argv)
{
#ifdef INTHEHUNT_PGO_GEN
    pgo_setup();
#endif
    install_crash_note();
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stderr, NULL, _IOLBF, 0);
    wchar_t **wide = calloc((size_t)argc + 1, sizeof *wide);
    if (!wide) return 1;
    for (int i = 0; i < argc; ++i) {
        int n = MultiByteToWideChar(CP_UTF8, 0, argv[i], -1, NULL, 0);
        if (n <= 0 || !(wide[i] = malloc((size_t)n * sizeof **wide))) return 1;
        MultiByteToWideChar(CP_UTF8, 0, argv[i], -1, wide[i], n);
    }
    return wmain(argc, wide);
}
