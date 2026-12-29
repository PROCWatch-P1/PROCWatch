"""The only place that talks to the C core: one child process per request.

The request and reply format is described in docs/protocol.md.
"""
import json
import subprocess

from . import config
from .errors import ApiError

STATUS = {
    "INVALID_ARGUMENT": 400,
    "INVALID_JSON": 400,
    "INVALID_PID": 400,
    "INVALID_SIGNAL": 400,
    "PERMISSION_DENIED": 403,
    "FORBIDDEN_TARGET": 403,
    "NOT_FOUND": 404,
    "PID_REUSED": 409,
}


def call(request: dict) -> dict:
    try:
        run = subprocess.run(
            [config.CORE_PATH],
            input=json.dumps(request, separators=(",", ":")).encode(),
            capture_output=True,
            timeout=config.CORE_TIMEOUT,
        )
    except subprocess.TimeoutExpired:
        raise ApiError(504, "CORE_TIMEOUT", "The process core did not answer in time")
    except OSError:
        raise ApiError(503, "CORE_UNAVAILABLE", "The process core is not available")

    try:
        # Process names are arbitrary bytes, so replace anything that is not UTF-8.
        reply = json.loads(run.stdout.decode(errors="replace"))
        if reply["ok"] and run.returncode == 0:
            return reply
        code, message = reply["error"]["code"], reply["error"]["message"]
    except (ValueError, KeyError, TypeError):
        raise ApiError(502, "CORE_FAILED", "The process core failed")
    raise ApiError(STATUS.get(code, 502), code, message)


def _process(record: dict) -> dict:
    """Core record -> the shape the API returns."""
    return {
        "pid": record["pid"],
        "ppid": record["ppid"],
        "name": record["name"],
        "state": record["state"],
        "uid": record["uid"],
        "cpu_percent": record["cpu_percent"] or 0.0,
        "cpu_seconds": record["cpu_time_sec"],
        "rss_kb": record["rss_kb"],
        "threads": record["threads"],
        "nice": record["nice"],
        "start_time": record["starttime"],
    }


def list_processes(sort="pid", order="asc", search="", sample_ms=200) -> list[dict]:
    request = {"action": "list", "sort": sort, "order": order, "sample_ms": sample_ms}
    if search:
        request["filter"] = search
    return [_process(r) for r in call(request)["processes"]]


def get_process(pid: int) -> dict:
    return _process(call({"action": "get", "pid": pid})["process"])


def tree() -> list[dict]:
    """Nest the core's flat node list (children are PIDs) under its roots."""
    reply = call({"action": "tree"})
    nodes = {n["pid"]: n for n in reply["nodes"]}
    for node in nodes.values():
        node["children"] = [nodes[pid] for pid in node["children"]]
    return [nodes[pid] for pid in reply["roots"]]


def signal(pid: int, name: str, start_time: int) -> dict:
    reply = call({"action": "signal", "pid": pid, "signal": f"SIG{name}",
                  "expect_starttime": start_time})
    return {"pid": pid, "signal": name, "state": reply["state_after"]}


def renice(pid: int, nice: int, start_time: int) -> dict:
    reply = call({"action": "renice", "pid": pid, "nice": nice,
                  "expect_starttime": start_time})
    return {"pid": pid, "previous_nice": reply["nice_before"], "nice": reply["nice_after"]}
