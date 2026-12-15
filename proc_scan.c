/*
 * proc_scan.c - scan /proc and parse /proc/[pid]/stat and /proc/[pid]/status.
 *
 * Every process is treated as a resource that may disappear at any moment:
 * a PID listed by readdir() can exit before we open its files, so ENOENT /
 * ESRCH while reading one process is counted as "vanished", not as a failure
 * of the whole scan.
 */
#include "proc_scan.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PID_MAX_LIMIT 4194304LL /* Linux upper bound for pid_max (2^22) */
#define STAT_BUF 4096

const char *proc_root(void)
{
    const char *r = getenv("PROCWATCH_PROC_ROOT");
    return (r && *r) ? r : "/proc";
}

long proc_clk_tck(void)
{
    static long tck = 0;
    if (tck == 0) {
        tck = sysconf(_SC_CLK_TCK);
        if (tck <= 0)
            tck = 100; /* Linux default; sysconf failure is very unlikely */
    }
    return tck;
}

int proc_pid_valid(long long pid)
{
    return pid >= 1 && pid <= PID_MAX_LIMIT;
}

/* Read a small file completely with open()/read()/close(). */
static ssize_t read_file(const char *path, char *buf, size_t cap)
{
    int fd;
    size_t total = 0;

    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    while (total + 1 < cap) {
        ssize_t n = read(fd, buf + total, cap - 1 - total);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        if (n == 0)
            break;
        total += (size_t)n;
    }
    buf[total] = '\0';
    if (close(fd) < 0)
        return -1;
    return (ssize_t)total;
}

static int parse_ull(const char *s, unsigned long long *out)
{
    char *end;
    if (!s || !*s || *s == '-')
        return -1;
    errno = 0;
    *out = strtoull(s, &end, 10);
    return (errno || *end) ? -1 : 0;
}

static int parse_ll(const char *s, long long *out)
{
    char *end;
    if (!s || !*s)
        return -1;
    errno = 0;
    *out = strtoll(s, &end, 10);
    return (errno || *end) ? -1 : 0;
}

/*
 * /proc/[pid]/stat looks like:   1234 (my prog) S 1 1234 ... utime stime ...
 * The command name may contain spaces and ')' so we use the LAST ')'.
 */
static int parse_stat(const char *buf, proc_record *rec)
{
    const char *open_p = strchr(buf, '(');
    const char *close_p = strrchr(buf, ')');
    char rest[STAT_BUF];
    char *tok[64];
    int ntok = 0;
    long long ll;
    unsigned long long ull;
    size_t name_len;

    if (!open_p || !close_p || close_p < open_p)
        return -1;

    name_len = (size_t)(close_p - open_p - 1);
    if (name_len >= sizeof(rec->name))
        name_len = sizeof(rec->name) - 1;
    memcpy(rec->name, open_p + 1, name_len);
    rec->name[name_len] = '\0';

    /* Tokenise everything after ") " - token 0 is field 3 (state). */
    snprintf(rest, sizeof(rest), "%s", close_p + 1);
    for (char *save = NULL, *t = strtok_r(rest, " \n", &save); t && ntok < 64;
         t = strtok_r(NULL, " \n", &save))
        tok[ntok++] = t;
    if (ntok < 22)
        return -1;

    if (strlen(tok[0]) != 1 || !isalpha((unsigned char)tok[0][0]))
        return -1;
    rec->state = tok[0][0];

    if (parse_ll(tok[1], &ll) || ll < 0) return -1;           /* field 4  ppid       */
    rec->ppid = (pid_t)ll;
    if (parse_ull(tok[11], &rec->utime)) return -1;           /* field 14 utime      */
    if (parse_ull(tok[12], &rec->stime)) return -1;           /* field 15 stime      */
    if (parse_ll(tok[15], &ll)) return -1;                    /* field 18 priority   */
    rec->priority = (long)ll;
    if (parse_ll(tok[16], &ll) || ll < -20 || ll > 19) return -1; /* field 19 nice */
    rec->nice = (long)ll;
    if (parse_ll(tok[17], &ll) || ll < 0) return -1;          /* field 20 threads    */
    rec->threads = (long)ll;
    if (parse_ull(tok[19], &rec->starttime)) return -1;       /* field 22 starttime  */
    if (parse_ull(tok[20], &ull)) return -1;                  /* field 23 vsize (B)  */
    rec->vsize_kb = ull / 1024;
    if (parse_ll(tok[21], &ll) || ll < 0) return -1;          /* field 24 rss pages  */
    {
        long page = sysconf(_SC_PAGESIZE);
        if (page <= 0)
            page = 4096;
        /* fallback only: VmRSS from /proc/[pid]/status overrides this when present */
        rec->rss_kb = (unsigned long long)ll * (unsigned long long)(page / 1024);
    }
    return 0;
}

/* /proc/[pid]/status: we take Uid (real) and VmRSS (kB, more precise). */
static int parse_status(const char *path, proc_record *rec)
{
    FILE *fp = fopen(path, "re");
    char line[256];

    if (!fp)
        return -1;
    while (fgets(line, sizeof(line), fp)) {
        unsigned long long v;
        if (strncmp(line, "Uid:", 4) == 0) {
            if (sscanf(line + 4, "%llu", &v) == 1)
                rec->uid = (unsigned int)v;
        } else if (strncmp(line, "VmRSS:", 6) == 0) {
            if (sscanf(line + 6, "%llu", &v) == 1)
                rec->rss_kb = v;
        }
    }
    if (ferror(fp)) {
        int saved = errno;
        fclose(fp);
        errno = saved;
        return -1;
    }
    if (fclose(fp) != 0)
        return -1;
    return 0;
}

int proc_read_one(pid_t pid, proc_record *rec)
{
    char path[PATH_MAX];
    char buf[STAT_BUF];

    if (!proc_pid_valid(pid)) {
        errno = EINVAL;
        return -1;
    }
    memset(rec, 0, sizeof(*rec));
    rec->pid = pid;
    rec->cpu_percent = -1.0;

    snprintf(path, sizeof(path), "%s/%d/stat", proc_root(), (int)pid);
    if (read_file(path, buf, sizeof(buf)) < 0)
        return -1; /* errno from open/read: ENOENT => process gone */
    if (parse_stat(buf, rec) < 0) {
        errno = EINVAL;
        return -1;
    }

    snprintf(path, sizeof(path), "%s/%d/status", proc_root(), (int)pid);
    if (parse_status(path, rec) < 0) {
        /* stat was readable but status vanished: process exited in between */
        if (errno == ENOENT || errno == ESRCH)
            return -1;
        /* other status errors are non-fatal: keep the stat data */
    }
    return 0;
}

static int snapshot_push(proc_snapshot *snap, const proc_record *rec)
{
    if (snap->count == snap->capacity) {
        size_t newcap = snap->capacity ? snap->capacity * 2 : 256;
        proc_record *p = realloc(snap->items, newcap * sizeof(*p));
        if (!p)
            return -1;
        snap->items = p;
        snap->capacity = newcap;
    }
    snap->items[snap->count++] = *rec;
    return 0;
}

static int is_all_digits(const char *s)
{
    if (!*s)
        return 0;
    for (; *s; s++)
        if (!isdigit((unsigned char)*s))
            return 0;
    return 1;
}

int proc_scan_all(proc_snapshot *snap)
{
    DIR *dir;
    struct dirent *de;

    memset(snap, 0, sizeof(*snap));
    dir = opendir(proc_root());
    if (!dir)
        return -1;

    for (;;) {
        long long pid;
        proc_record rec;

        errno = 0;
        de = readdir(dir);
        if (!de) {
            if (errno != 0) { /* readdir error, not end of directory */
                int saved = errno;
                closedir(dir);
                proc_snapshot_free(snap);
                errno = saved;
                return -1;
            }
            break;
        }
        if (!is_all_digits(de->d_name))
            continue; /* skip "self", "cpuinfo", ... */
        if (parse_ll(de->d_name, &pid) || !proc_pid_valid(pid))
            continue;

        if (proc_read_one((pid_t)pid, &rec) < 0) {
            if (errno == ENOENT || errno == ESRCH)
                snap->vanished++;
            else
                snap->denied++; /* EACCES or malformed: skip, keep scanning */
            continue;
        }
        if (snapshot_push(snap, &rec) < 0) {
            closedir(dir);
            proc_snapshot_free(snap);
            errno = ENOMEM;
            return -1;
        }
    }
    if (closedir(dir) < 0) {
        proc_snapshot_free(snap);
        return -1;
    }
    return 0;
}

void proc_snapshot_free(proc_snapshot *snap)
{
    free(snap->items);
    snap->items = NULL;
    snap->count = snap->capacity = 0;
}

const proc_record *proc_snapshot_find(const proc_snapshot *snap, pid_t pid)
{
    for (size_t i = 0; i < snap->count; i++)
        if (snap->items[i].pid == pid)
            return &snap->items[i];
    return NULL;
}
