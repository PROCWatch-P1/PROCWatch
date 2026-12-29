# procwatch-core protocol

The backend starts `procwatch-core`, writes one flat JSON object to stdin and
reads one JSON object from stdout. Exit status: 0 ok, 1 request error, 2 internal error.
One-off use: `./procwatch-core '<json>'`.

| action | fields | success reply |
|--------|--------|---------------|
| `version` | | `version`, `proc_root`, `clk_tck` |
| `list` | `sort` (pid, cpu, mem, state, name, threads), `order` (asc, desc), `filter`, `limit`, `sample_ms` (0-5000), `format` (json, text) | `processes[]`, `count`, `matched`, `vanished`, `unreadable` |
| `get` | `pid`, `sample_ms` | `process` |
| `tree` | `format` | `roots[]` (PIDs), `nodes[]` with `children[]` |
| `signal` | `pid`, `signal` (SIGTERM, SIGKILL, SIGSTOP, SIGCONT), `expect_starttime` | `state_before`, `state_after`, `exists_after` |
| `renice` | `pid`, `nice` (-20..19), `expect_starttime` | `nice_before`, `nice_after` |

Errors: `{"ok":false,"error":{"code":"...","message":"..."}}` with codes such as
`INVALID_JSON`, `INVALID_ARGUMENT`, `INVALID_PID`, `INVALID_SIGNAL`, `UNKNOWN_ACTION`,
`NOT_FOUND`, `PERMISSION_DENIED`, `FORBIDDEN_TARGET`, `PID_REUSED`.
