# ProcWatch
A browser-based Linux process monitor and manager for lab and small-server administrators.

Live: _Sprint 4_ · Demo video: _Sprint 4_

> **Status: Sprint 1 (v0.1).** The C OS core (`procwatch-core`) is done. The backend,
> database and frontend are added in Sprints 2 and 3.

## Features (Sprint 1, OS core)
- Scans `/proc` for every process: PID, PPID, name, state, CPU time, CPU %, RSS memory, threads, nice
- Process tree: each PID is linked to its PPID, and processes whose parent is missing become roots
- Sorts by pid, cpu, mem, state, name or threads, and filters by PID or name
- Sends SIGTERM, SIGKILL, SIGSTOP and SIGCONT, and reports the real state afterwards
- Changes priority with `setpriority()` and reads the result back with `getpriority()`
- Returns a JSON error for every failure, with a stable error code and exit status

## How the OS core works
```
backend ──fork/exec──▶ procwatch-core ──opendir/readdir──▶ /proc/[pid]/{stat,status}
   │   JSON on stdin          │            kill() / setpriority() / getpriority()
   ◀────── JSON on stdout ────┘   exit 0 = ok · 1 = request error · 2 = internal error
```

| Concern | Implementation |
|---------|----------------|
| System calls | `opendir/readdir/closedir`, `open/read/close`, `fopen/fgets`, `kill`, `setpriority`, `getpriority`, `sysconf(_SC_CLK_TCK)`, `clock_gettime`, `nanosleep` |
| Parsing | `stat` is split at the **last** `)` so names like `my (weird) prog` parse correctly. Every numeric field is range-checked |
| CPU % | Two scans `sample_ms` apart: Δ(utime+stime) / CLK_TCK / Δt × 100. A PID only counts when its `starttime` matches in both scans |
| Data structures | A growable array of `proc_record`, an open-addressing hash table from PID to index, and CSR child lists for the tree (O(n)) |
| Robustness | Every return value is checked. A PID that vanishes mid-scan is counted as `vanished`. PID ≤ 1 and the core's own PID are refused. The PID is re-checked before every signal, with an optional `expect_starttime` guard against PID reuse. Requests are capped at 64 KB. `SIGPIPE` is ignored. The tests run clean under valgrind and ASan |

The full request and response format is in [docs/protocol.md](docs/protocol.md).

## Run it locally (Linux)
```bash
make                 # builds ./procwatch-core
make test            # fixture tests + live signal tests
make valgrind        # same tests under valgrind
make demo            # guided live terminal demo
```
Examples:
```bash
./procwatch-core '{"action":"list","sort":"mem","order":"desc","limit":5,"format":"text"}'
./procwatch-core '{"action":"tree","format":"text"}'
echo '{"action":"list","sort":"cpu","order":"desc","sample_ms":1000,"limit":5}' | ./procwatch-core
sleep 300 & ./procwatch-core "{\"action\":\"signal\",\"pid\":$!,\"signal\":\"SIGSTOP\"}"
./procwatch-core < tests/requests/list_top_mem.json
```
Prepared sample input: `tests/make_fixtures.sh DIR` builds a fake `/proc`. Point the core at it with
`PROCWATCH_PROC_ROOT=DIR`. Control actions are disabled in that mode.

## Architecture
React frontend → FastAPI backend → `procwatch-core` (child process) · PostgreSQL for users, roles and history ·
Docker Compose on a Linux VM. See the proposal.

## Tech stack
C11 (gcc/clang, Make) · GitHub Actions · later: Python FastAPI, PostgreSQL, React, Docker Compose

## Team
| Name | Sprint 1 work | GitHub |
|------|---------------|--------|
| Aaleen Shakir | `/proc` scanner, renice | |
| Huzaifa Ahmed (F2024266231) | JSON protocol, CPU %, sort/filter | |
| Haris Farooq | Makefile, CI, signals | |
| Huzaifa Ahmed (F20242661195) | process tree, tests, demo | |

## AI usage
_List the tools you used and what you used them for, as the handbook requires._

## Licence
MIT
