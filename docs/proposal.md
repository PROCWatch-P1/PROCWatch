# Proposal - ProcWatch (CC323L, Fall 2026, Section v15)

Project: P1 from the catalogue.

Members: Aaleen Shakir (F2024266249), Huzaifa Ahmed (F2024266231),
Haris Farooq (F2024266218), Huzaifa Ahmed (F20242661195)

## Problem and users
Small-server administrators and student developers need to find processes that
use too much CPU or memory, understand parent-child relationships, and respond
when a process hangs. `top` and `htop` are not convenient away from the machine.

## What makes ours different
A live process table, a process tree and per-process history graphs in one web
application, backed by a native C core, with role-based permissions so only an
administrator can terminate, stop, continue or renice.

## OS core
System calls: `opendir`, `readdir`, `fopen`/`fgets`, `open`/`read`/`close`,
`kill`, `setpriority`, `getpriority`. Algorithms: scan `/proc`, compute CPU %
from two samples, build the tree from PID and PPID, sort and filter. Data
structures: dynamic array, PID-to-index lookup, child index lists.

Communication: **child process**. Each request starts the core, sends JSON on
stdin and reads JSON from stdout, with a timeout. Each request is one short job,
so a daemon's extra lifecycle is not needed.

## Architecture
```
React (browser) -> nginx -> FastAPI -> procwatch-core (C) -> Linux /proc
                               |
                           PostgreSQL
Deployment: Linux VM + Docker Compose
```

## Stack and hosting
- React: responsive interactive screens.
- FastAPI: small REST API with input validation.
- PostgreSQL: related users, roles and history records.
- C: required for the OS core.
- Linux VM with Docker Compose: needed to see and control host processes.

## Risks
1. The host restricts `/proc` or signals: move to an eligible Linux VM; keep a labelled local demo.
2. Processes exit during a scan or action: check every result and re-check the PID before acting.

## Sprint 1 plan
Board: https://github.com/orgs/PROCWatch-P1/projects/1
