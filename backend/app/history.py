"""Background collector that stores a snapshot every HISTORY_INTERVAL seconds."""
import logging
import threading

from . import config, core_client, db

log = logging.getLogger("procwatch.history")


def collect_once() -> int:
    rows = core_client.list_processes(sample_ms=500)
    with db.connect() as conn, conn.cursor() as cur:
        cur.executemany(
            """
            WITH p AS (
                INSERT INTO processes (pid, start_time, name) VALUES (%s, %s, %s)
                ON CONFLICT (pid, start_time) DO UPDATE SET name = EXCLUDED.name
                RETURNING id
            )
            INSERT INTO process_samples (process_id, cpu_percent, rss_kb, threads, state)
            SELECT id, %s, %s, %s, %s FROM p
            """,
            [
                (r["pid"], r["start_time"], r["name"].replace("\x00", ""),
                 r["cpu_percent"], r["rss_kb"], r["threads"], r["state"])
                for r in rows
            ],
        )
        cur.execute(
            "DELETE FROM process_samples WHERE captured_at < now() - make_interval(hours => %s)",
            (config.HISTORY_HOURS,),
        )
        cur.execute(
            "DELETE FROM processes p WHERE NOT EXISTS "
            "(SELECT 1 FROM process_samples s WHERE s.process_id = p.id)"
        )
    return len(rows)


def run(stop: threading.Event) -> None:
    while not stop.wait(config.HISTORY_INTERVAL):
        try:
            collect_once()
        except Exception:  # keep collecting after a database or core failure
            log.exception("could not store a snapshot")
