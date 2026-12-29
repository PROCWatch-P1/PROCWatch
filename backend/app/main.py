import logging
import threading
import time
from contextlib import asynccontextmanager
from typing import Literal

import psycopg
from fastapi import Depends, FastAPI, Path, Query, Request
from fastapi.exceptions import RequestValidationError
from fastapi.responses import JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, ConfigDict, Field
from starlette.exceptions import HTTPException

from . import config, core_client, db, demo, history, security
from .errors import ApiError
from .security import admin_user, current_user

log = logging.getLogger("procwatch")
PID = Path(ge=1, le=4194304)


@asynccontextmanager
async def lifespan(_: FastAPI):
    db.init()
    stop = threading.Event()
    if config.HISTORY_INTERVAL > 0:
        threading.Thread(target=history.run, args=(stop,), daemon=True).start()
    yield
    stop.set()


app = FastAPI(
    title="ProcWatch API",
    version="1.0.0",
    lifespan=lifespan,
    docs_url="/api/docs",
    openapi_url="/api/openapi.json",
)


def error(status: int, code: str, message: str) -> JSONResponse:
    return JSONResponse({"error": {"code": code, "message": message}}, status)


@app.exception_handler(ApiError)
def on_api_error(_: Request, exc: ApiError):
    return error(exc.status, exc.code, exc.message)


@app.exception_handler(RequestValidationError)
def on_invalid(_: Request, exc: RequestValidationError):
    first = exc.errors()[0]
    field = ".".join(str(part) for part in first["loc"][1:])
    return error(422, "INVALID_INPUT", f"{field}: {first['msg']}")


@app.exception_handler(HTTPException)
def on_http(_: Request, exc: HTTPException):
    return error(exc.status_code, "HTTP_ERROR", str(exc.detail))


@app.exception_handler(psycopg.Error)
def on_database(_: Request, exc: psycopg.Error):
    log.error("database error: %s", exc)
    return error(503, "DATABASE_ERROR", "The database is not available")


# Slows password guessing: 5 failures per username locks it for one minute.
_failures: dict[str, list[float]] = {}


class Login(BaseModel):
    model_config = ConfigDict(extra="forbid")
    username: str = Field(min_length=1, max_length=50)
    password: str = Field(min_length=1, max_length=200)


class SignalRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    signal: Literal["TERM", "KILL", "STOP", "CONT"]
    start_time: int = Field(ge=0)


class PriorityRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    nice: int = Field(ge=-20, le=19, strict=True)
    start_time: int = Field(ge=0)


@app.get("/api/health")
def health():
    core_client.get_process(1)
    with db.connect() as conn:
        conn.execute("SELECT 1")
    return {"status": "ok"}


@app.post("/api/auth/login")
def login(body: Login):
    now = time.monotonic()
    recent = [t for t in _failures.get(body.username, []) if now - t < 60]
    if len(recent) >= 5:
        raise ApiError(429, "TOO_MANY_ATTEMPTS", "Too many attempts. Wait one minute.")
    with db.connect() as conn:
        user = conn.execute(
            "SELECT u.id, u.username, u.password_hash, r.name AS role "
            "FROM users u JOIN roles r ON r.id = u.role_id WHERE u.username = %s",
            (body.username,),
        ).fetchone()
    if not user or not security.verify_password(body.password, user["password_hash"]):
        if user:  # only real accounts, so the dictionary cannot grow without limit
            _failures[body.username] = recent + [now]
        raise ApiError(401, "BAD_CREDENTIALS", "Wrong username or password")
    _failures.pop(body.username, None)
    return {
        "token": security.make_token(user["id"]),
        "username": user["username"],
        "role": user["role"],
        "demo": config.DEMO_LOAD and user["role"] == "admin",
    }


@app.post("/api/demo/load")
def demo_load(_: dict = Depends(admin_user)):
    if not config.DEMO_LOAD:
        raise ApiError(404, "NOT_FOUND", "The demo load is turned off on this server")
    return {"pids": demo.start(), "seconds": config.DEMO_SECONDS}


@app.get("/api/processes")
def processes(
    search: str = Query("", max_length=100),
    sort: Literal["pid", "cpu", "mem", "state", "name", "threads"] = "pid",
    order: Literal["asc", "desc"] = "asc",
    _: dict = Depends(current_user),
):
    rows = core_client.list_processes(sort, order, search, config.LIST_SAMPLE_MS)
    return {"processes": rows}


@app.get("/api/processes/tree")
def tree(_: dict = Depends(current_user)):
    return {"roots": core_client.tree()}


@app.get("/api/processes/{pid}")
def detail(pid: int = PID, _: dict = Depends(current_user)):
    return core_client.get_process(pid)


@app.get("/api/processes/{pid}/history")
def process_history(
    pid: int = PID,
    start_time: int = Query(ge=0),
    limit: int = Query(120, ge=1, le=1000),
    _: dict = Depends(current_user),
):
    with db.connect() as conn:
        rows = conn.execute(
            "SELECT s.captured_at, s.cpu_percent, s.rss_kb, s.threads, s.state "
            "FROM process_samples s JOIN processes p ON p.id = s.process_id "
            "WHERE p.pid = %s AND p.start_time = %s "
            "ORDER BY s.captured_at DESC LIMIT %s",
            (pid, start_time, limit),
        ).fetchall()
    return {"samples": rows[::-1]}


def control(user: dict, action: str, pid: int, run):
    """Run a signal or renice and record it, whether it worked or not."""

    def record(result: str):
        with db.connect() as conn:
            conn.execute(
                "INSERT INTO audit_log (user_id, action, pid, result) VALUES (%s,%s,%s,%s)",
                (user["id"], action, pid, result),
            )

    try:
        target = core_client.get_process(pid)
        if target["name"] in config.PROTECTED_NAMES:
            raise ApiError(403, "PROTECTED", f"{target['name']} is a protected process")
        data = run()
    except ApiError as exc:
        record(exc.code)
        raise
    record("OK")
    return data


@app.post("/api/processes/{pid}/signal")
def send_signal(body: SignalRequest, pid: int = PID, user: dict = Depends(admin_user)):
    return control(user, f"SIG{body.signal}", pid,
                   lambda: core_client.signal(pid, body.signal, body.start_time))


@app.post("/api/processes/{pid}/priority")
def set_priority(body: PriorityRequest, pid: int = PID, user: dict = Depends(admin_user)):
    return control(user, f"RENICE {body.nice}", pid,
                   lambda: core_client.renice(pid, body.nice, body.start_time))


@app.get("/api/audit")
def audit(_: dict = Depends(admin_user)):
    with db.connect() as conn:
        rows = conn.execute(
            "SELECT a.id, u.username, a.action, a.pid, a.result, a.created_at "
            "FROM audit_log a JOIN users u ON u.id = a.user_id "
            "ORDER BY a.id DESC LIMIT 100"
        ).fetchall()
    return {"entries": rows}


# Mounted last so that every /api route above wins.
if config.STATIC_DIR:
    app.mount("/", StaticFiles(directory=config.STATIC_DIR, html=True), name="web")
