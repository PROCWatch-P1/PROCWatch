/*
 * proc_ctl.h - process control: signals and scheduling priority.
 */
#ifndef PROCWATCH_PROC_CTL_H
#define PROCWATCH_PROC_CTL_H

#include <sys/types.h>

/* Map "SIGTERM"/"TERM"/"15" etc. to an allowed signal number, or -1.
 * Only SIGTERM, SIGKILL, SIGSTOP and SIGCONT are accepted. */
int ctl_parse_signal(const char *name);
const char *ctl_signal_name(int sig);

/* Refuse targets that must never be signalled from the dashboard:
 * PID <= 1 (init / kill(-1) semantics), the core itself and its parent. */
int ctl_pid_allowed(pid_t pid);

/* kill(pid, sig). Returns 0 or -1 with errno (ESRCH, EPERM, EINVAL). */
int ctl_send_signal(pid_t pid, int sig);

/* getpriority/setpriority wrappers. Returns 0 or -1 with errno. */
int ctl_get_nice(pid_t pid, int *nice_out);
int ctl_set_nice(pid_t pid, int nice_value);

#endif
