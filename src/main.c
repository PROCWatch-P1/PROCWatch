/*
 * procwatch-core - ProcWatch OS core (Sprint 1).
 *
 * Protocol (child-process model, see docs/protocol.md):
 *   the backend starts this binary, writes ONE JSON object to stdin,
 *   closes stdin and reads ONE JSON object from stdout.
 *
 *   echo '{"action":"list","sort":"mem","order":"desc","limit":5}' | ./procwatch-core
 *
 * Exit status: 0 = ok, 1 = request/operation error (JSON error on stdout),
 *              2 = internal error (JSON error on stdout when possible).
 */
#include "json.h"
#include "proc_ctl.h"
#include "proc_scan.h"
#include "proc_tree.h"

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PROCWATCH_VERSION "0.1.0"
#define MAX_REQUEST 65536
#define MAX_SAMPLE_MS 5000

enum { EXIT_OKAY = 0, EXIT_REQ_ERR = 1, EXIT_INTERNAL = 2 };

static const char *g_action = "unknown";

/* ------------------------------------------------------------------ output */

static int emit_error(int exit_code, const char *code, int err, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

static int emit_error(int exit_code, const char *code, int err, const char *fmt, ...)
{
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    printf("{\"ok\":false,\"action\":");
    json_write_string(stdout, g_action);
    printf(",\"error\":{\"code\":");
    json_write_string(stdout, code);
    printf(",\"message\":");
    json_write_string(stdout, msg);
    if (err)
        printf(",\"errno\":%d,\"strerror\":", err), json_write_string(stdout, strerror(err));
    printf("}}\n");
    return exit_code;
}

/* Map errno from a per-process operation to a stable error code. */
static int emit_errno(pid_t pid, int err, const char *what)
{
    switch (err) {
    case ENOENT:
    case ESRCH:
        return emit_error(EXIT_REQ_ERR, "NOT_FOUND", err, "process %d does not exist (it may have exited)", (int)pid);
    case EPERM:
    case EACCES:
        return emit_error(EXIT_REQ_ERR, "PERMISSION_DENIED", err, "not permitted to %s process %d", what, (int)pid);
    case EINVAL:
        return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", err, "invalid argument while trying to %s process %d", what, (int)pid);
    default:
        return emit_error(EXIT_INTERNAL, "OS_ERROR", err, "failed to %s process %d", what, (int)pid);
    }
}

static void write_record(FILE *out, const proc_record *r)
{
    double cpu_sec = (double)(r->utime + r->stime) / (double)proc_clk_tck();
    fprintf(out, "{\"pid\":%d,\"ppid\":%d,\"name\":", (int)r->pid, (int)r->ppid);
    json_write_string(out, r->name);
    fprintf(out, ",\"state\":\"%c\",\"uid\":%u,\"utime_ticks\":%llu,\"stime_ticks\":%llu,"
                 "\"cpu_time_sec\":%.2f,",
            r->state, r->uid, r->utime, r->stime, cpu_sec);
    if (r->cpu_percent >= 0)
        fprintf(out, "\"cpu_percent\":%.1f,", r->cpu_percent);
    else
        fprintf(out, "\"cpu_percent\":null,");
    fprintf(out, "\"rss_kb\":%llu,\"vsize_kb\":%llu,\"threads\":%ld,\"priority\":%ld,\"nice\":%ld,"
                 "\"starttime\":%llu}",
            r->rss_kb, r->vsize_kb, r->threads, r->priority, r->nice, r->starttime);
}

/* --------------------------------------------------------------- helpers */

static void sleep_ms(long ms)
{
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
        ;
}

static double now_sec(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int ci_contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0)
        return 1;
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == n)
            return 1;
    }
    return 0;
}

static int read_request(char *buf, size_t cap, size_t *len)
{
    size_t total = 0;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf + total, cap - 1 - total);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            break;
        total += (size_t)n;
        if (total >= cap - 1) {
            errno = EMSGSIZE;
            return -1;
        }
    }
    buf[total] = '\0';
    *len = total;
    return 0;
}

/* Optional integer field with range check. Returns 0, or emits an error and returns -1. */
static int opt_int(const json_object *req, const char *key, long long lo, long long hi,
                   long long def, long long *out, int *rc)
{
    if (!json_has(req, key)) {
        *out = def;
        return 0;
    }
    if (json_get_int(req, key, out) < 0) {
        *rc = emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"%s\" must be an integer", key);
        return -1;
    }
    if (*out < lo || *out > hi) {
        *rc = emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"%s\" must be between %lld and %lld", key, lo, hi);
        return -1;
    }
    return 0;
}

static int require_pid(const json_object *req, pid_t *pid, int *rc)
{
    long long v;
    if (!json_has(req, "pid")) {
        *rc = emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"pid\" is required");
        return -1;
    }
    if (json_get_int(req, "pid", &v) < 0 || !proc_pid_valid(v)) {
        *rc = emit_error(EXIT_REQ_ERR, "INVALID_PID", 0, "\"pid\" must be an integer between 1 and 4194304");
        return -1;
    }
    *pid = (pid_t)v;
    return 0;
}

/* CPU usage = delta(utime+stime) / CLK_TCK / elapsed wall time * 100.
 * A record only gets a value when the same process (same PID AND same
 * starttime) is present in both samples. */
static int sample_cpu(proc_snapshot *snap, long ms)
{
    proc_snapshot first;
    pid_index idx;
    double t0, t1;

    if (proc_scan_all(&first) < 0)
        return -1;
    t0 = now_sec();
    sleep_ms(ms);
    if (proc_scan_all(snap) < 0) {
        proc_snapshot_free(&first);
        return -1;
    }
    t1 = now_sec();
    if (pid_index_build(&idx, &first) < 0) {
        proc_snapshot_free(&first);
        proc_snapshot_free(snap);
        return -1;
    }
    double elapsed = (t1 - t0) > 0 ? (t1 - t0) : (double)ms / 1000.0;
    for (size_t i = 0; i < snap->count; i++) {
        proc_record *r = &snap->items[i];
        size_t j = pid_index_get(&idx, r->pid);
        if (j == (size_t)-1 || first.items[j].starttime != r->starttime)
            continue; /* new process (or PID reused) */
        unsigned long long a = first.items[j].utime + first.items[j].stime;
        unsigned long long b = r->utime + r->stime;
        double d = b >= a ? (double)(b - a) : 0.0;
        r->cpu_percent = d / (double)proc_clk_tck() / elapsed * 100.0;
    }
    pid_index_free(&idx);
    proc_snapshot_free(&first);
    return 0;
}

static int scan(proc_snapshot *snap, long sample_ms)
{
    return sample_ms > 0 ? sample_cpu(snap, sample_ms) : proc_scan_all(snap);
}

/* ------------------------------------------------------------------ sort */

static enum { SORT_PID, SORT_CPU, SORT_MEM, SORT_STATE, SORT_NAME, SORT_THREADS } g_sort;
static int g_desc;

static int cmp_records(const void *pa, const void *pb)
{
    const proc_record *a = pa, *b = pb;
    int c = 0;
    switch (g_sort) {
    case SORT_CPU: {
        /* sampled cpu_percent if present, else total CPU time */
        double x = a->cpu_percent >= 0 ? a->cpu_percent : (double)(a->utime + a->stime);
        double y = b->cpu_percent >= 0 ? b->cpu_percent : (double)(b->utime + b->stime);
        c = (x > y) - (x < y);
        break;
    }
    case SORT_MEM: c = (a->rss_kb > b->rss_kb) - (a->rss_kb < b->rss_kb); break;
    case SORT_STATE: c = (a->state > b->state) - (a->state < b->state); break;
    case SORT_NAME: c = strcmp(a->name, b->name); break;
    case SORT_THREADS: c = (a->threads > b->threads) - (a->threads < b->threads); break;
    case SORT_PID: break;
    }
    if (c == 0)
        c = (a->pid > b->pid) - (a->pid < b->pid); /* stable tie-break */
    return g_desc ? -c : c;
}

/* --------------------------------------------------------------- actions */

static int action_list(const json_object *req)
{
    proc_snapshot snap;
    long long sample_ms, limit;
    int rc = 0;
    const char *sort = json_get_string(req, "sort");
    const char *order = json_get_string(req, "order");
    const char *filter = json_get_string(req, "filter");
    const char *format = json_get_string(req, "format");

    if (opt_int(req, "sample_ms", 0, MAX_SAMPLE_MS, 0, &sample_ms, &rc) < 0) return rc;
    if (opt_int(req, "limit", 0, 1000000, 0, &limit, &rc) < 0) return rc;

    if (!sort || strcmp(sort, "pid") == 0) g_sort = SORT_PID;
    else if (strcmp(sort, "cpu") == 0) g_sort = SORT_CPU;
    else if (strcmp(sort, "mem") == 0) g_sort = SORT_MEM;
    else if (strcmp(sort, "state") == 0) g_sort = SORT_STATE;
    else if (strcmp(sort, "name") == 0) g_sort = SORT_NAME;
    else if (strcmp(sort, "threads") == 0) g_sort = SORT_THREADS;
    else return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"sort\" must be one of pid, cpu, mem, state, name, threads");

    if (!order || strcmp(order, "asc") == 0) g_desc = 0;
    else if (strcmp(order, "desc") == 0) g_desc = 1;
    else return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"order\" must be asc or desc");

    if (format && strcmp(format, "json") != 0 && strcmp(format, "text") != 0)
        return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"format\" must be json or text");

    if (scan(&snap, (long)sample_ms) < 0) {
        int e = errno;
        return emit_error(EXIT_INTERNAL, "SCAN_FAILED", e, "could not scan %s", proc_root());
    }

    /* filter in place: PID exact match, or case-insensitive name substring */
    if (filter && *filter) {
        char *end;
        long fp = strtol(filter, &end, 10);
        int numeric = (*end == '\0');
        size_t k = 0;
        for (size_t i = 0; i < snap.count; i++) {
            const proc_record *r = &snap.items[i];
            if ((numeric && r->pid == fp) || ci_contains(r->name, filter))
                snap.items[k++] = *r;
        }
        snap.count = k;
    }
    qsort(snap.items, snap.count, sizeof(proc_record), cmp_records);
    size_t shown = (limit > 0 && (size_t)limit < snap.count) ? (size_t)limit : snap.count;

    if (format && strcmp(format, "text") == 0) {
        printf("%7s %7s %-16s %s %4s %4s %10s %9s %6s\n",
               "PID", "PPID", "NAME", "S", "NI", "THR", "RSS(KB)", "CPU(s)", "CPU%");
        for (size_t i = 0; i < shown; i++) {
            const proc_record *r = &snap.items[i];
            char pct[16] = "-";
            if (r->cpu_percent >= 0)
                snprintf(pct, sizeof(pct), "%.1f", r->cpu_percent);
            printf("%7d %7d %-16.16s %c %4ld %4ld %10llu %9.2f %6s\n", (int)r->pid, (int)r->ppid,
                   r->name, r->state, r->nice, r->threads, r->rss_kb,
                   (double)(r->utime + r->stime) / (double)proc_clk_tck(), pct);
        }
        printf("-- %zu shown, %zu matched, %zu vanished during scan, %zu unreadable\n",
               shown, snap.count, snap.vanished, snap.denied);
    } else {
        printf("{\"ok\":true,\"action\":\"list\",\"version\":\"%s\",\"timestamp\":%lld,"
               "\"clk_tck\":%ld,\"sample_ms\":%lld,\"count\":%zu,\"matched\":%zu,"
               "\"vanished\":%zu,\"unreadable\":%zu,\"processes\":[",
               PROCWATCH_VERSION, (long long)time(NULL), proc_clk_tck(), sample_ms, shown,
               snap.count, snap.vanished, snap.denied);
        for (size_t i = 0; i < shown; i++) {
            if (i)
                putchar(',');
            write_record(stdout, &snap.items[i]);
        }
        printf("]}\n");
    }
    proc_snapshot_free(&snap);
    return EXIT_OKAY;
}

static int action_get(const json_object *req)
{
    pid_t pid;
    long long sample_ms;
    int rc = 0;
    proc_record rec;

    if (require_pid(req, &pid, &rc) < 0) return rc;
    if (opt_int(req, "sample_ms", 0, MAX_SAMPLE_MS, 0, &sample_ms, &rc) < 0) return rc;

    if (proc_read_one(pid, &rec) < 0)
        return emit_errno(pid, errno, "read");

    if (sample_ms > 0) {
        proc_record later;
        double t0 = now_sec();
        sleep_ms((long)sample_ms);
        if (proc_read_one(pid, &later) < 0 || later.starttime != rec.starttime)
            return emit_error(EXIT_REQ_ERR, "NOT_FOUND", ESRCH, "process %d exited during sampling", (int)pid);
        double el = now_sec() - t0;
        if (el <= 0) el = (double)sample_ms / 1000.0;
        unsigned long long a = rec.utime + rec.stime, b = later.utime + later.stime;
        later.cpu_percent = (b >= a ? (double)(b - a) : 0.0) / (double)proc_clk_tck() / el * 100.0;
        rec = later;
    }
    printf("{\"ok\":true,\"action\":\"get\",\"process\":");
    write_record(stdout, &rec);
    printf("}\n");
    return EXIT_OKAY;
}

static void print_tree_text(const proc_tree *t, size_t i, int depth)
{
    const proc_record *r = &t->snap->items[i];
    for (int d = 0; d < depth; d++)
        fputs(d == depth - 1 ? "`-- " : "    ", stdout);
    printf("%s (%d) [%c]\n", r->name, (int)r->pid, r->state);
    if (depth > 512)
        return; /* defensive: /proc cannot form cycles, but never recurse forever */
    for (size_t k = 0; k < t->child_count[i]; k++)
        print_tree_text(t, t->child_list[t->child_start[i] + k], depth + 1);
}

static int cmp_pid(const void *pa, const void *pb)
{
    const proc_record *a = pa, *b = pb;
    return (a->pid > b->pid) - (a->pid < b->pid);
}

static int action_tree(const json_object *req)
{
    proc_snapshot snap;
    proc_tree tree;
    const char *format = json_get_string(req, "format");

    if (format && strcmp(format, "json") != 0 && strcmp(format, "text") != 0)
        return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"format\" must be json or text");
    if (proc_scan_all(&snap) < 0) {
        int e = errno;
        return emit_error(EXIT_INTERNAL, "SCAN_FAILED", e, "could not scan %s", proc_root());
    }
    qsort(snap.items, snap.count, sizeof(proc_record), cmp_pid);
    if (proc_tree_build(&tree, &snap) < 0) {
        proc_snapshot_free(&snap);
        return emit_error(EXIT_INTERNAL, "OUT_OF_MEMORY", ENOMEM, "could not build process tree");
    }

    if (format && strcmp(format, "text") == 0) {
        for (size_t r = 0; r < tree.root_count; r++)
            print_tree_text(&tree, tree.roots[r], 0);
        printf("-- %zu processes, %zu roots/orphans, %zu vanished during scan\n",
               snap.count, tree.root_count, snap.vanished);
    } else {
        printf("{\"ok\":true,\"action\":\"tree\",\"count\":%zu,\"vanished\":%zu,\"roots\":[",
               snap.count, snap.vanished);
        for (size_t r = 0; r < tree.root_count; r++)
            printf("%s%d", r ? "," : "", (int)snap.items[tree.roots[r]].pid);
        printf("],\"nodes\":[");
        for (size_t i = 0; i < snap.count; i++) {
            const proc_record *p = &snap.items[i];
            printf("%s{\"pid\":%d,\"ppid\":%d,\"name\":", i ? "," : "", (int)p->pid, (int)p->ppid);
            json_write_string(stdout, p->name);
            printf(",\"state\":\"%c\",\"children\":[", p->state);
            for (size_t k = 0; k < tree.child_count[i]; k++)
                printf("%s%d", k ? "," : "", (int)snap.items[tree.child_list[tree.child_start[i] + k]].pid);
            printf("]}");
        }
        printf("]}\n");
    }
    proc_tree_free(&tree);
    proc_snapshot_free(&snap);
    return EXIT_OKAY;
}

/* Common checks before any control action. Fills *before. */
static int precheck_control(const json_object *req, pid_t *pid, proc_record *before, int *rc)
{
    long long expect;

    if (require_pid(req, pid, rc) < 0)
        return -1;
    if (!ctl_pid_allowed(*pid)) {
        *rc = emit_error(EXIT_REQ_ERR, "FORBIDDEN_TARGET", 0,
                         "refusing to act on PID %d (PID 1 and the core itself are protected)", (int)*pid);
        return -1;
    }
    if (strcmp(proc_root(), "/proc") != 0) {
        *rc = emit_error(EXIT_REQ_ERR, "FIXTURE_MODE", 0,
                         "control actions are disabled while PROCWATCH_PROC_ROOT points at a fixture");
        return -1;
    }
    /* Re-check the PID right before acting on it. */
    if (proc_read_one(*pid, before) < 0) {
        *rc = emit_errno(*pid, errno, "inspect");
        return -1;
    }
    /* Optional PID-reuse guard: the caller passes the starttime it saw in the table. */
    if (json_has(req, "expect_starttime")) {
        if (json_get_int(req, "expect_starttime", &expect) < 0 || expect < 0) {
            *rc = emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"expect_starttime\" must be a non-negative integer");
            return -1;
        }
        if ((unsigned long long)expect != before->starttime) {
            *rc = emit_error(EXIT_REQ_ERR, "PID_REUSED", 0,
                             "PID %d now belongs to a different process; refresh and retry", (int)*pid);
            return -1;
        }
    }
    return 0;
}

static int action_signal(const json_object *req)
{
    pid_t pid;
    proc_record before, after;
    int rc = 0, sig, exists = 0;
    const char *signame = json_get_string(req, "signal");

    sig = ctl_parse_signal(signame);
    if (sig < 0)
        return emit_error(EXIT_REQ_ERR, "INVALID_SIGNAL", 0,
                          "\"signal\" must be one of SIGTERM, SIGKILL, SIGSTOP, SIGCONT");
    if (precheck_control(req, &pid, &before, &rc) < 0)
        return rc;

    if (ctl_send_signal(pid, sig) < 0)
        return emit_errno(pid, errno, "signal");

    /* Observe the effect: poll up to ~1 s for the expected state change. */
    for (int i = 0; i < 40; i++) {
        exists = (proc_read_one(pid, &after) == 0 && after.starttime == before.starttime);
        if (!exists) break;
        if ((sig == SIGSTOP && (after.state == 'T' || after.state == 't')) ||
            (sig == SIGCONT && after.state != 'T' && after.state != 't') ||
            ((sig == SIGTERM || sig == SIGKILL) && (after.state == 'Z' || after.state == 'X')))
            break;
        sleep_ms(25);
    }

    printf("{\"ok\":true,\"action\":\"signal\",\"pid\":%d,\"name\":", (int)pid);
    json_write_string(stdout, before.name);
    printf(",\"signal\":\"%s\",\"signal_number\":%d,\"state_before\":\"%c\",",
           ctl_signal_name(sig), sig, before.state);
    if (exists)
        printf("\"exists_after\":true,\"state_after\":\"%c\"}\n", after.state);
    else
        printf("\"exists_after\":false,\"state_after\":null}\n");
    return EXIT_OKAY;
}

static int action_renice(const json_object *req)
{
    pid_t pid;
    proc_record before;
    long long nice_req;
    int rc = 0, old_nice, new_nice;

    if (!json_has(req, "nice"))
        return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"nice\" is required (-20..19)");
    if (opt_int(req, "nice", -20, 19, 0, &nice_req, &rc) < 0)
        return rc;
    if (precheck_control(req, &pid, &before, &rc) < 0)
        return rc;

    if (ctl_get_nice(pid, &old_nice) < 0)
        return emit_errno(pid, errno, "read priority of");
    if (ctl_set_nice(pid, (int)nice_req) < 0)
        return emit_errno(pid, errno, "renice");
    if (ctl_get_nice(pid, &new_nice) < 0)
        return emit_errno(pid, errno, "read priority of");

    printf("{\"ok\":true,\"action\":\"renice\",\"pid\":%d,\"name\":", (int)pid);
    json_write_string(stdout, before.name);
    printf(",\"nice_before\":%d,\"nice_after\":%d}\n", old_nice, new_nice);
    return EXIT_OKAY;
}

static void usage(FILE *out)
{
    fprintf(out,
            "procwatch-core %s - ProcWatch OS core\n"
            "usage: echo '<json request>' | procwatch-core\n"
            "       procwatch-core '<json request>'\n\n"
            "actions:\n"
            "  {\"action\":\"version\"}\n"
            "  {\"action\":\"list\", \"sort\":\"pid|cpu|mem|state|name|threads\", \"order\":\"asc|desc\",\n"
            "   \"filter\":\"name-or-pid\", \"limit\":N, \"sample_ms\":0..5000, \"format\":\"json|text\"}\n"
            "  {\"action\":\"get\", \"pid\":N, \"sample_ms\":0..5000}\n"
            "  {\"action\":\"tree\", \"format\":\"json|text\"}\n"
            "  {\"action\":\"signal\", \"pid\":N, \"signal\":\"SIGTERM|SIGKILL|SIGSTOP|SIGCONT\", \"expect_starttime\":T}\n"
            "  {\"action\":\"renice\", \"pid\":N, \"nice\":-20..19, \"expect_starttime\":T}\n",
            PROCWATCH_VERSION);
}

int main(int argc, char **argv)
{
    static char buf[MAX_REQUEST];
    char err[160];
    json_object req;
    const char *text;
    const char *action;

    /* A closed stdout (backend went away) must not kill us with SIGPIPE mid-write. */
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR)
        return emit_error(EXIT_INTERNAL, "OS_ERROR", errno, "could not ignore SIGPIPE");

    if (argc > 2) {
        usage(stderr);
        return EXIT_REQ_ERR;
    }
    if (argc == 2) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
            usage(stdout);
            return EXIT_OKAY;
        }
        if (strcmp(argv[1], "--version") == 0) {
            printf("procwatch-core %s\n", PROCWATCH_VERSION);
            return EXIT_OKAY;
        }
        text = argv[1];
    } else {
        size_t len;
        if (read_request(buf, sizeof(buf), &len) < 0) {
            if (errno == EMSGSIZE)
                return emit_error(EXIT_REQ_ERR, "REQUEST_TOO_LARGE", 0, "request exceeds %d bytes", MAX_REQUEST - 1);
            return emit_error(EXIT_INTERNAL, "IO_ERROR", errno, "could not read request from stdin");
        }
        text = buf;
    }

    if (json_parse_flat(text, &req, err, sizeof(err)) < 0)
        return emit_error(EXIT_REQ_ERR, "INVALID_JSON", 0, "%s", err);

    action = json_get_string(&req, "action");
    if (!action)
        return emit_error(EXIT_REQ_ERR, "INVALID_ARGUMENT", 0, "\"action\" (string) is required");
    g_action = action;

    int rc;
    if (strcmp(action, "list") == 0) rc = action_list(&req);
    else if (strcmp(action, "get") == 0) rc = action_get(&req);
    else if (strcmp(action, "tree") == 0) rc = action_tree(&req);
    else if (strcmp(action, "signal") == 0) rc = action_signal(&req);
    else if (strcmp(action, "renice") == 0) rc = action_renice(&req);
    else if (strcmp(action, "version") == 0) {
        printf("{\"ok\":true,\"action\":\"version\",\"version\":\"%s\",\"proc_root\":", PROCWATCH_VERSION);
        json_write_string(stdout, proc_root());
        printf(",\"clk_tck\":%ld}\n", proc_clk_tck());
        rc = EXIT_OKAY;
    } else {
        g_action = "unknown";
        rc = emit_error(EXIT_REQ_ERR, "UNKNOWN_ACTION", 0,
                        "unknown action; expected list, get, tree, signal, renice or version");
    }

    if (fflush(stdout) != 0)
        return EXIT_INTERNAL;
    return rc;
}
