"""Settings, all taken from environment variables."""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def _required(name: str, minimum: int) -> str:
    value = os.environ.get(name, "")
    if len(value) < minimum:
        raise RuntimeError(f"Set {name} to at least {minimum} characters")
    return value


DATABASE_URL = os.environ.get("DATABASE_URL", "postgresql://procwatch@db/procwatch")
CORE_PATH = os.environ.get("CORE_PATH", str(ROOT / "procwatch-core"))
CORE_TIMEOUT = float(os.environ.get("CORE_TIMEOUT", "5"))
JWT_SECRET = _required("JWT_SECRET", 32)
ADMIN_PASSWORD = _required("ADMIN_PASSWORD", 8)
VIEWER_PASSWORD = _required("VIEWER_PASSWORD", 8)
TOKEN_HOURS = int(os.environ.get("TOKEN_HOURS", "8"))
HISTORY_INTERVAL = int(os.environ.get("HISTORY_INTERVAL", "10"))  # 0 disables
HISTORY_HOURS = int(os.environ.get("HISTORY_HOURS", "6"))
# Processes that keep the server itself alive; nobody may signal them from the web.
PROTECTED_NAMES = set(
    os.environ.get(
        "PROTECTED_NAMES",
        "systemd,sshd,dockerd,containerd,containerd-shim,docker-proxy,postgres,"
        "nginx,uvicorn,caddy",
    ).split(",")
)
# Single-server hosting (see Dockerfile.render): the API also serves the web app.
STATIC_DIR = os.environ.get("STATIC_DIR", "")
LIST_SAMPLE_MS = int(os.environ.get("LIST_SAMPLE_MS", "200"))
# Lets an admin start two short-lived CPU hogs, for hosts without a shell.
DEMO_LOAD = os.environ.get("DEMO_LOAD", "") == "1"
DEMO_SECONDS = int(os.environ.get("DEMO_SECONDS", "120"))
