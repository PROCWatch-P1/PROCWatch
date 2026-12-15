/*
 * proc_scan.h - read process records from the Linux /proc pseudo-filesystem.
 */
#ifndef PROCWATCH_PROC_SCAN_H
#define PROCWATCH_PROC_SCAN_H

#include <sys/types.h>

#define PROC_NAME_MAX 64

typedef struct {
    pid_t pid;
    pid_t ppid;
    char name[PROC_NAME_MAX];       /* comm from /proc/[pid]/stat            */
    char state;                     /* R S D Z T t I X ...                    */
    unsigned int uid;               /* real UID from /proc/[pid]/status       */
    unsigned long long utime;       /* user CPU time, clock ticks             */
    unsigned long long stime;       /* system CPU time, clock ticks           */
    unsigned long long starttime;   /* ticks after boot (detects PID reuse)   */
    long priority;                  /* kernel priority field                  */
    long nice;                      /* nice value -20..19                     */
    long threads;                   /* number of threads                      */
    unsigned long long vsize_kb;    /* virtual memory size                    */
    unsigned long long rss_kb;      /* resident set size (VmRSS)              */
    double cpu_percent;             /* filled by sampling, -1 if not sampled  */
} proc_record;

typedef struct {
    proc_record *items;  /* dynamically allocated array      */
    size_t count;
    size_t capacity;
    size_t vanished;     /* processes that exited mid-scan   */
    size_t denied;       /* processes we could not read      */
} proc_snapshot;

/* Root of the proc filesystem. "/proc" unless PROCWATCH_PROC_ROOT is set
 * (used by the test-suite to scan a prepared fixture directory). */
const char *proc_root(void);

/* Read one process. Returns 0, or -1 with errno set (ENOENT/ESRCH = gone,
 * EACCES = permission denied, EINVAL = malformed record). */
int proc_read_one(pid_t pid, proc_record *rec);

/* Scan every numeric entry of /proc. Returns 0 or -1 (errno set). */
int proc_scan_all(proc_snapshot *snap);

void proc_snapshot_free(proc_snapshot *snap);

/* Find a record by PID (linear; use proc_tree's lookup for bulk work). */
const proc_record *proc_snapshot_find(const proc_snapshot *snap, pid_t pid);

/* Clock ticks per second (sysconf(_SC_CLK_TCK), never 0). */
long proc_clk_tck(void);

/* Validate a PID string/number range used by every action. */
int proc_pid_valid(long long pid);

#endif
