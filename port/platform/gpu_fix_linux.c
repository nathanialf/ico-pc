/*
 * port/platform/gpu_fix_linux.c: see gpu_fix_linux.h.
 */
#include "gpu_fix_linux.h"

#if ICO_GPU_ACCESS_BUILD

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int ico_gpu_fix_name_ok(const char *s)
{
    size_t n = 0;

    if (s == NULL || s[0] == '\0' || s[0] == '-') {
        return 0;
    }
    for (; s[n] != '\0'; n++) {
        const char c = s[n];
        if (n >= 32 || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
            return 0;
        }
    }
    return 1;
}

/* an executable file at path under root */
static int runnable(const char *root, const char *path)
{
    char p[1024];
    size_t r = root != NULL ? strlen(root) : 0;
    struct stat st;

    while (r > 0 && root[r - 1] == '/') {
        r--;
    }
    snprintf(p, sizeof p, "%.*s%s", (int)r, root != NULL ? root : "", path);
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0111) != 0;
}

void ico_gpu_fix_plan(const IcoGpuAccessFacts *f, const char *root, IcoGpuFixRunner run,
                      IcoGpuFixPlan *p)
{
    memset(p, 0, sizeof *p);
    p->probeStatus = -1;
    if (run == NULL) {
        run = ico_gpu_fix_run_real;
    }
    if (f == NULL || !f->cros || f->kase != ICO_GPU_ACCESS_NO_GROUP) {
        p->offer = ICO_GPU_FIX_NOT_HERE;
        return;
    }
    if (!ico_gpu_fix_name_ok(f->nodeGroup) || !ico_gpu_fix_name_ok(f->user)) {
        p->offer = ICO_GPU_FIX_BAD_NAME;
        return;
    }
    snprintf(p->group, sizeof p->group, "%.32s", f->nodeGroup); /* checked: 32 at most */
    snprintf(p->user, sizeof p->user, "%.32s", f->user);
    snprintf(p->shown, sizeof p->shown, "sudo usermod -aG %s %s", p->group, p->user);
    if (!runnable(root, ICO_GPU_FIX_SUDO) || !runnable(root, ICO_GPU_FIX_USERMOD)) {
        p->offer = ICO_GPU_FIX_NO_SUDO;
        return;
    }
    {
        const char *const probe[] = {ICO_GPU_FIX_SUDO, "-n", "true", NULL};
        int st = -1;

        if (run(probe, &st, p->probeErr, sizeof p->probeErr) != 0) {
            st = -1;
        }
        p->probeStatus = st;
    }
    p->offer = p->probeStatus == 0 ? ICO_GPU_FIX_OFFER : ICO_GPU_FIX_SUDO_PASSWORD;
}

int ico_gpu_fix_argv(const IcoGpuFixPlan *p, const char *argv[7])
{
    if (p == NULL || p->offer != ICO_GPU_FIX_OFFER) {
        return -1;
    }
    argv[0] = ICO_GPU_FIX_SUDO;
    argv[1] = "-n";
    argv[2] = ICO_GPU_FIX_USERMOD;
    argv[3] = "-aG";
    argv[4] = p->group;
    argv[5] = p->user;
    argv[6] = NULL;
    return 0;
}

IcoGpuFixResult ico_gpu_fix_apply(const IcoGpuFixPlan *p, int confirmed, IcoGpuFixRunner run,
                                  int *status, char *err, size_t errSize)
{
    const char *argv[7];

    *status = -1;
    if (errSize > 0) {
        err[0] = '\0';
    }
    if (ico_gpu_fix_argv(p, argv) != 0) {
        return ICO_GPU_FIX_NOT_OFFERED;
    }
    if (confirmed != 1) {
        return ICO_GPU_FIX_NOT_CONFIRMED; /* the gate: nothing runs without the button */
    }
    if (run == NULL) {
        run = ico_gpu_fix_run_real;
    }
    if (run(argv, status, err, errSize) != 0) {
        return ICO_GPU_FIX_FAILED;
    }
    return *status == 0 ? ICO_GPU_FIX_DONE : ICO_GPU_FIX_FAILED;
}

const char *ico_gpu_fix_offer_name(IcoGpuFixOffer o)
{
    switch (o) {
    case ICO_GPU_FIX_NOT_HERE:
        return "not offered (not ChromeOS's Linux environment with the device's group missing)";
    case ICO_GPU_FIX_BAD_NAME:
        return "not offered (the group's or the user's name is not one the command may carry)";
    case ICO_GPU_FIX_NO_SUDO:
        return "not offered (no " ICO_GPU_FIX_SUDO " or no " ICO_GPU_FIX_USERMOD ")";
    case ICO_GPU_FIX_SUDO_PASSWORD:
        return "not offered (sudo -n true failed: sudo would ask for a password)";
    case ICO_GPU_FIX_OFFER:
        return "offered (sudo -n true succeeded: no password needed)";
    default:
        return "?";
    }
}

const char *ico_gpu_fix_result_name(IcoGpuFixResult r)
{
    switch (r) {
    case ICO_GPU_FIX_NOT_CONFIRMED:
        return "not run: the player did not choose it";
    case ICO_GPU_FIX_NOT_OFFERED:
        return "not run: not offered";
    case ICO_GPU_FIX_DONE:
        return "done";
    case ICO_GPU_FIX_FAILED:
        return "failed";
    default:
        return "?";
    }
}

/* --- the real runner ------------------------------------------------------- */

static long long nowMs(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int ico_gpu_fix_run_real(const char *const argv[], int *status, char *err, size_t errSize)
{
    int pipeFd[2];
    pid_t pid;
    size_t got = 0;
    int wst = 0, ended = 0;

    *status = -1;
    if (errSize > 0) {
        err[0] = '\0';
    }
    if (argv == NULL || argv[0] == NULL || pipe(pipeFd) != 0) {
        snprintf(err, errSize, "could not start: %s", strerror(errno));
        return -1;
    }
    /* neither end leaks into another program the game starts later */
    (void)fcntl(pipeFd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pipeFd[1], F_SETFD, FD_CLOEXEC);
    pid = fork();
    if (pid < 0) {
        snprintf(err, errSize, "could not start: %s", strerror(errno));
        close(pipeFd[0]);
        close(pipeFd[1]);
        return -1;
    }
    if (pid == 0) {
        /* the child: no terminal input (sudo -n never asks anyway), its
           error output and its output into the pipe, no shell */
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, 0);
        }
        dup2(pipeFd[1], 1);
        dup2(pipeFd[1], 2);
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(pipeFd[1]);
    const long long t0 = nowMs();
    for (;;) {
        struct pollfd pfd = {pipeFd[0], POLLIN, 0};
        const long long left = ICO_GPU_FIX_TIMEOUT_MS - (nowMs() - t0);

        if (left <= 0) {
            break;
        }
        const int r = poll(&pfd, 1, (int)(left < 100 ? left : 100));
        if (r > 0) {
            char buf[256];
            const ssize_t n = read(pipeFd[0], buf, sizeof buf);
            if (n > 0) {
                for (ssize_t i = 0; i < n && got + 1 < errSize; i++) {
                    if (buf[i] == '\n' && got > 0) {
                        got = errSize; /* the first line is kept */
                        break;
                    }
                    if (buf[i] != '\n') {
                        err[got++] = buf[i];
                        err[got] = '\0';
                    }
                }
            }
        }
        if (waitpid(pid, &wst, WNOHANG) == pid) {
            ended = 1;
            break;
        }
    }
    close(pipeFd[0]);
    if (!ended) {
        kill(pid, SIGKILL);
        waitpid(pid, &wst, 0);
        snprintf(err, errSize, "given up after %d ms", ICO_GPU_FIX_TIMEOUT_MS);
        return -1;
    }
    *status = WIFEXITED(wst) ? WEXITSTATUS(wst) : WIFSIGNALED(wst) ? 128 + WTERMSIG(wst) : -1;
    if (*status == 127 && errSize > 0 && err[0] == '\0') {
        snprintf(err, errSize, "%s could not be run", argv[0]);
    }
    return 0;
}

#endif /* ICO_GPU_ACCESS_BUILD */
