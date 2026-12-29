import os
import subprocess
import time

import pytest
from fastapi.testclient import TestClient

from app import config, history, main


@pytest.fixture(scope="module")
def client():
    with TestClient(main.app) as c:
        yield c


def auth(client, user):
    reply = client.post(
        "/api/auth/login",
        json={"username": user, "password": os.environ[f"{user.upper()}_PASSWORD"]},
    )
    assert reply.status_code == 200
    return {"Authorization": f"Bearer {reply.json()['token']}"}


@pytest.fixture
def child():
    proc = subprocess.Popen(["sleep", "60"])
    yield proc
    proc.kill()
    proc.wait()


def start_time(client, headers, pid):
    return client.get(f"/api/processes/{pid}", headers=headers).json()["start_time"]


def test_health(client):
    assert client.get("/api/health").json() == {"status": "ok"}


@pytest.mark.parametrize("path", ["/api/processes", "/api/processes/tree", "/api/audit"])
def test_needs_login(client, path):
    reply = client.get(path)
    assert reply.status_code == 401
    assert reply.json()["error"]["code"] == "UNAUTHENTICATED"


def test_wrong_password_and_bad_input(client):
    reply = client.post("/api/auth/login", json={"username": "admin", "password": "no"})
    assert reply.status_code == 401
    assert client.post("/api/auth/login", json={}).status_code == 422


def test_viewer_can_read_but_not_control(client, child):
    headers = auth(client, "viewer")
    pids = [p["pid"] for p in client.get("/api/processes", headers=headers).json()["processes"]]
    assert child.pid in pids
    reply = client.post(
        f"/api/processes/{child.pid}/signal",
        headers=headers,
        json={"signal": "KILL", "start_time": 0},
    )
    assert reply.status_code == 403
    assert child.poll() is None


def test_admin_controls_and_audit(client, child):
    headers = auth(client, "admin")
    started = start_time(client, headers, child.pid)
    reply = client.post(
        f"/api/processes/{child.pid}/priority",
        headers=headers,
        json={"nice": 5, "start_time": started},
    )
    assert reply.json()["nice"] == 5
    reply = client.post(
        f"/api/processes/{child.pid}/signal",
        headers=headers,
        json={"signal": "TERM", "start_time": started},
    )
    assert reply.status_code == 200
    child.wait(timeout=5)
    entries = client.get("/api/audit", headers=headers).json()["entries"]
    assert entries[0]["action"] == "SIGTERM" and entries[0]["result"] == "OK"


def test_history_is_stored(client, child):
    headers = auth(client, "viewer")
    started = start_time(client, headers, child.pid)
    history.collect_once()
    history.collect_once()
    reply = client.get(
        f"/api/processes/{child.pid}/history?start_time={started}", headers=headers
    )
    assert len(reply.json()["samples"]) == 2


def test_input_validation_and_protection(client):
    headers = auth(client, "admin")
    assert client.get("/api/processes/0", headers=headers).status_code == 422
    assert client.get("/api/processes/4000000", headers=headers).status_code == 404
    reply = client.post(
        "/api/processes/1/signal", headers=headers, json={"signal": "HUP", "start_time": 0}
    )
    assert reply.status_code == 422
    reply = client.post(
        "/api/processes/1/signal", headers=headers, json={"signal": "KILL", "start_time": 0}
    )
    assert reply.status_code == 403


def test_core_failures_are_clean(client, monkeypatch):
    headers = auth(client, "admin")
    monkeypatch.setattr(config, "CORE_PATH", "/does/not/exist")
    reply = client.get("/api/processes", headers=headers)
    assert (reply.status_code, reply.json()["error"]["code"]) == (503, "CORE_UNAVAILABLE")


def test_search_and_sort(client, child):
    headers = auth(client, "viewer")
    reply = client.get("/api/processes?search=sleep&sort=mem&order=desc", headers=headers)
    rows = reply.json()["processes"]
    assert child.pid in [p["pid"] for p in rows]
    assert [p["rss_kb"] for p in rows] == sorted((p["rss_kb"] for p in rows), reverse=True)
    assert client.get("/api/processes?sort=colour", headers=headers).status_code == 422


def test_demo_load_is_admin_only_and_off_by_default(client, monkeypatch):
    assert client.post("/api/demo/load", headers=auth(client, "viewer")).status_code == 403
    admin = auth(client, "admin")
    assert client.post("/api/demo/load", headers=admin, json={}).status_code == 404
    monkeypatch.setattr(config, "DEMO_LOAD", True)
    monkeypatch.setattr(config, "DEMO_SECONDS", 2)
    pids = client.post("/api/demo/load", headers=admin, json={}).json()["pids"]
    assert len(pids) == 2
    assert client.post("/api/demo/load", headers=admin, json={}).status_code == 409
    time.sleep(3)
    assert client.get(f"/api/processes/{pids[0]}", headers=admin).status_code == 404


def test_tree(client, child):
    stack = client.get("/api/processes/tree", headers=auth(client, "viewer")).json()["roots"]
    while stack:
        node = stack.pop()
        if node["pid"] == os.getpid():
            assert child.pid in [c["pid"] for c in node["children"]]
            return
        stack.extend(node["children"])
    pytest.fail("test process not in tree")
