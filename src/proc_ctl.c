/*
 * proc_ctl.c - send signals with kill() and change priority with setpriority().
 */
#include "proc_ctl.h"

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <unistd.h>

static const struct {
    int sig;
    const char *name;
} allowed[] = {
    {SIGTERM, "SIGTERM"},
    {SIGKILL, "SIGKILL"},
    {SIGSTOP, "SIGSTOP"},
    {SIGCONT, "SIGCONT"},
};

int ctl_parse_signal(const char *name)
{
    if (!name || !*name)
        return -1;
    for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++) {
        if (strcasecmp(name, allowed[i].name) == 0 ||
            strcasecmp(name, allowed[i].name + 3) == 0) /* "TERM" */
            return allowed[i].sig;
    }
    /* numeric form, e.g. "15" */
    char *end;
    long v = strtol(name, &end, 10);
    if (*end == '\0') {
        for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
            if (allowed[i].sig == v)
                return allowed[i].sig;
    }
    return -1;
}

const char *ctl_signal_name(int sig)
{
    for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
        if (allowed[i].sig == sig)
            return allowed[i].name;
    return "UNKNOWN";
}

int ctl_pid_allowed(pid_t pid)
{
    /* getppid() is the backend that started this core */
    return pid > 1 && pid != getpid() && pid != getppid();
}

int ctl_send_signal(pid_t pid, int sig)
{
    if (!ctl_pid_allowed(pid) || ctl_parse_signal(ctl_signal_name(sig)) < 0) {
        errno = EINVAL;
        return -1;
    }
    return kill(pid, sig);
}

int ctl_get_nice(pid_t pid, int *nice_out)
{
    /* getpriority() can legitimately return -1, so errno must be cleared first */
    errno = 0;
    int v = getpriority(PRIO_PROCESS, (id_t)pid);
    if (v == -1 && errno != 0)
        return -1;
    *nice_out = v;
    return 0;
}

int ctl_set_nice(pid_t pid, int nice_value)
{
    if (!ctl_pid_allowed(pid) || nice_value < -20 || nice_value > 19) {
        errno = EINVAL;
        return -1;
    }

    /* On Linux setpriority() changes ONE thread, so apply it to every thread
     * listed in /proc/[pid]/task to renice the whole process. */
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/task", (int)pid);
    DIR *dir = opendir(path);
    if (!dir) {
        if (errno == ENOENT)
            errno = ESRCH;
        return -1;
    }
    int err = 0;
    while (!err) {
        errno = 0;
        struct dirent *de = readdir(dir);
        if (!de) {
            err = errno;
            break;
        }
        long tid = strtol(de->d_name, NULL, 10);
        if (tid > 0 && setpriority(PRIO_PROCESS, (id_t)tid, nice_value) != 0 &&
            (errno != ESRCH || tid == (long)pid)) /* a helper thread may exit */
            err = errno;
    }
    if (closedir(dir) != 0 && !err)
        err = errno;
    errno = err;
    return err ? -1 : 0;
}
