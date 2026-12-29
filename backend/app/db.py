from pathlib import Path

import psycopg
from psycopg.rows import dict_row

from . import config, security

MIGRATIONS = Path(__file__).resolve().parents[1] / "migrations"


def connect():
    """Use as `with connect() as conn:`; commits on success, rolls back on error."""
    return psycopg.connect(config.DATABASE_URL, row_factory=dict_row, connect_timeout=3)


def init() -> None:
    with connect() as conn:
        for path in sorted(MIGRATIONS.glob("*.sql")):
            conn.execute(path.read_text())
        # Seed accounts. The environment is the source of truth for passwords.
        for username, password, role in (
            ("admin", config.ADMIN_PASSWORD, 1),
            ("viewer", config.VIEWER_PASSWORD, 2),
        ):
            conn.execute(
                "INSERT INTO users (username, password_hash, role_id) VALUES (%s,%s,%s) "
                "ON CONFLICT (username) DO UPDATE SET password_hash = EXCLUDED.password_hash",
                (username, security.hash_password(password), role),
            )
