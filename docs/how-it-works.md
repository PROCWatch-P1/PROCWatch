# How it works (viva preparation)

## One request, end to end
Browser `GET /api/processes` -> nginx -> `backend/app/main.py` (checks the token)
-> `core_client.py` starts `procwatch-core`, writes JSON to stdin -> `src/main.c`
parses it (`json.c`), scans `/proc` (`proc_scan.c`) -> JSON on stdout -> browser.

## Questions to be able to answer
- **Why split `stat` at the last `)`?** The process name may contain spaces or `)`.
- **How is CPU % computed?** (change in utime+stime) / CLK_TCK / elapsed time x 100.
- **What if a process exits mid-scan?** Opening its file fails with ENOENT; it is counted as vanished.
- **Why `start_time`?** PIDs are reused; PID plus start time identifies one process.
- **Why refuse PID 0, 1 and negatives?** `kill(0)` and `kill(-1)` hit whole groups; 1 is init.
- **Why clear `errno` before `getpriority`?** -1 is also a valid priority.
- **Why renice every thread?** Linux `setpriority` changes a single thread.
- **What is a zombie?** An exited process whose parent has not called `wait`.
- **Why a child process, not a daemon?** Each request is one short job; a crash affects only that request.
- **What happens if the core hangs?** `subprocess.run` times out and the API returns 504.
- **Where is the tree built?** `proc_tree.c`: a hash table PID -> index, then child lists.
- **Why does the API re-read the role from the database?** A token alone should not keep old rights.
- **Why are passwords hashed with scrypt and a salt?** So a database leak does not reveal them.
- **Why `pid: host`, `KILL`, `SYS_NICE` in Docker?** To see host processes, signal them and renice them.
