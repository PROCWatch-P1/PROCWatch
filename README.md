# ProcWatch
A browser-based Linux process monitor and manager for lab and small-server administrators.

Live: https://super-space-halibut-xrr5674jw6vqfppxj-8080.app.github.dev/ (GitHub Codespaces; online only while the codespace is running)

Demo video: https://drive.google.com/drive/folders/1itQK25UsmyueVZTGJzJC00DSCesJghVd

![Process table](docs/screenshots/main.png)

## Features
- Live process table with search and sort: PID, PPID, state, CPU %, CPU time, memory, threads, nice
- Process tree (processes with a missing parent appear as roots)
- Per-process detail page with CPU and memory history graphs stored in PostgreSQL
- Admins can terminate, force-kill, pause, resume and renice; viewers can only look
- Activity log of every admin action

![Process detail](docs/screenshots/detail.png)

## How the OS core works
```
backend --fork/exec--> procwatch-core --opendir/readdir--> /proc/[pid]/{stat,status}
   |   JSON on stdin         |          kill() / setpriority() / getpriority()
   <------ JSON on stdout ---+   exit 0 = ok, 1 = request error, 2 = internal error
```
It scans `/proc`, computes CPU % from two samples, links PIDs to parents through a
hash table, and guards control actions (PID 1, itself and its parent are refused; the
start time protects against PID reuse). Protocol: [docs/protocol.md](docs/protocol.md).

## Architecture
```
React (browser) -> nginx -> FastAPI -> procwatch-core (C) -> Linux /proc
                               |
                           PostgreSQL (roles, users, processes, process_samples, audit_log)
```
API description: [docs/openapi.json](docs/openapi.json), or `/api/docs` on a running server.

## Results
Two CPU-bound processes pinned to one core, measured on the deployed app (GitHub Codespaces):

| | process A | process B |
|---|---|---|
| both nice 0 | 52.1 % | 47.3 % |
| B reniced to 10 | 88.8 % | 9.9 % |

Lowering B's priority cut its CPU share from 47.3 % to 9.9 %. Steps: [docs/deploy.md](docs/deploy.md).

## Run it locally (Linux)
```sh
git clone https://github.com/PROCWatch-P1/PROCWatch.git && cd PROCWatch
sh scripts/setup-env.sh   # passwords for "admin" and "viewer" are written to .env
docker compose up -d --build
```
Open http://localhost. Core only: `make test`, `make valgrind`, `make demo`.

## Tech stack
C11, Make · Python FastAPI · PostgreSQL · React, Vite · nginx, Docker Compose · GitHub Actions

## Team
| Name | Sprint 1 work | GitHub |
|------|---------------|--------|
| Aaleen Shakir | `/proc` scanner, renice | [@Aaleen-Shakir](https://github.com/Aaleen-Shakir) |
| Huzaifa Ahmed (F2024266231) | JSON protocol, CPU %, sort/filter | |
| Haris Farooq | Makefile, CI, signals | [@harisfarooq-hf](https://github.com/harisfarooq-hf) |
| Huzaifa Ahmed (F20242661195) | process tree, tests, demo | |

## AI usage
Claude (Anthropic) was used to reorganise and test the C core (tests, demo scripts,
renicing all threads) and to write most of the backend, frontend, Docker setup, CI
workflows and documentation. The team reviews, runs and must be able to explain the code.

## Licence
MIT
