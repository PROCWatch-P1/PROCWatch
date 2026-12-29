CREATE TABLE IF NOT EXISTS roles (
    id   SMALLINT PRIMARY KEY,
    name TEXT NOT NULL UNIQUE
);

CREATE TABLE IF NOT EXISTS users (
    id            SERIAL PRIMARY KEY,
    username      TEXT NOT NULL UNIQUE,
    password_hash TEXT NOT NULL,
    role_id       SMALLINT NOT NULL REFERENCES roles(id),
    created_at    TIMESTAMPTZ NOT NULL DEFAULT now()
);

-- A PID can be reused, so a process is identified by (pid, start_time).
CREATE TABLE IF NOT EXISTS processes (
    id         BIGSERIAL PRIMARY KEY,
    pid        INTEGER NOT NULL,
    start_time BIGINT NOT NULL,
    name       TEXT NOT NULL,
    UNIQUE (pid, start_time)
);

CREATE TABLE IF NOT EXISTS process_samples (
    id          BIGSERIAL PRIMARY KEY,
    process_id  BIGINT NOT NULL REFERENCES processes(id) ON DELETE CASCADE,
    captured_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    cpu_percent REAL NOT NULL,
    rss_kb      BIGINT NOT NULL,
    threads     INTEGER NOT NULL,
    state       CHAR(1) NOT NULL
);
CREATE INDEX IF NOT EXISTS process_samples_lookup
    ON process_samples (process_id, captured_at);
CREATE INDEX IF NOT EXISTS process_samples_age
    ON process_samples (captured_at);

CREATE TABLE IF NOT EXISTS audit_log (
    id         BIGSERIAL PRIMARY KEY,
    user_id    INTEGER NOT NULL REFERENCES users(id),
    action     TEXT NOT NULL,
    pid        INTEGER NOT NULL,
    result     TEXT NOT NULL,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
