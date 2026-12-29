import json
import os
import signal
import subprocess
import time
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = os.path.join(ROOT, "procwatch-core")


def core(request):
    text = request if isinstance(request, str) else json.dumps(request)
    run = subprocess.run([CORE], input=text.encode(), capture_output=True, timeout=10)
    return run.returncode, json.loads(run.stdout)


def state(pid):
    with open(f"/proc/{pid}/stat") as f:
        return f.read().rsplit(")", 1)[1].split()[0]


def wait_state(pid, wanted):
    for _ in range(100):
        if state(pid) in wanted:
            return True
        time.sleep(0.02)
    return False


class CoreTest(unittest.TestCase):
    def setUp(self):
        self.child = subprocess.Popen(["sleep", "60"])

    def tearDown(self):
        self.child.kill()
        self.child.wait()

    def test_list_has_child(self):
        code, out = core({"action": "list", "sample_ms": 50})
        self.assertEqual(code, 0)
        row = next(p for p in out["processes"] if p["pid"] == self.child.pid)
        self.assertEqual(row["ppid"], os.getpid())
        self.assertEqual(row["name"], "sleep")
        self.assertGreaterEqual(row["threads"], 1)
        self.assertGreater(row["rss_kb"], 0)

    def test_cpu_percent_of_busy_process(self):
        hog = subprocess.Popen([os.path.join(ROOT, "cpu_hog")])
        try:
            _, out = core({"action": "list", "sample_ms": 500})
            row = next(p for p in out["processes"] if p["pid"] == hog.pid)
            self.assertGreater(row["cpu_percent"], 25)
        finally:
            hog.kill()
            hog.wait()

    def test_tree_links_child_to_parent(self):
        _, out = core({"action": "tree"})
        node = next(n for n in out["nodes"] if n["pid"] == os.getpid())
        self.assertIn(self.child.pid, node["children"])

    def test_stop_continue_terminate(self):
        pid = self.child.pid
        for name, wanted in (("SIGSTOP", "T"), ("SIGCONT", "SR")):
            code, _ = core({"action": "signal", "pid": pid, "signal": name})
            self.assertEqual(code, 0)
            self.assertTrue(wait_state(pid, wanted), name)
        core({"action": "signal", "pid": pid, "signal": "SIGTERM"})
        self.assertEqual(self.child.wait(timeout=5), -signal.SIGTERM)

    def test_kill(self):
        core({"action": "signal", "pid": self.child.pid, "signal": "SIGKILL"})
        self.assertEqual(self.child.wait(timeout=5), -signal.SIGKILL)

    def test_renice(self):
        code, out = core({"action": "renice", "pid": self.child.pid, "nice": 10})
        self.assertEqual(code, 0)
        self.assertEqual(out["nice_after"], 10)
        self.assertEqual(os.getpriority(os.PRIO_PROCESS, self.child.pid), 10)

    def test_stale_start_time_is_refused(self):
        code, out = core({"action": "signal", "pid": self.child.pid,
                          "signal": "SIGKILL", "expect_starttime": 1})
        self.assertEqual((code, out["error"]["code"]), (1, "PID_REUSED"))
        self.assertIsNone(self.child.poll())

    def test_awkward_process_name(self):
        import shutil, tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, 'a) "b\\c')
            shutil.copy(shutil.which("sleep"), path)
            proc = subprocess.Popen([path, "30"])
            try:
                _, out = core({"action": "get", "pid": proc.pid})
                self.assertEqual(out["process"]["name"], 'a) "b\\c')
                self.assertEqual(out["process"]["ppid"], os.getpid())
            finally:
                proc.kill()
                proc.wait()

    def test_bad_requests(self):
        for text in ["", "nope", "[]", "{}", '{"action":"boom"}', '{"action":"get"}',
                     '{"action":"get","pid":-1}', '{"action":"get","pid":"1"}',
                     '{"action":"list",}', "x" * 70000,
                     '{"action":"signal","pid":99,"signal":"SIGHUP"}',
                     '{"action":"renice","pid":99,"nice":40}',
                     '{"action":"list","sort":"colour"}']:
            code, out = core(text)
            self.assertEqual(code, 1, text[:60])
            self.assertFalse(out["ok"], text[:60])

    def test_protected_and_missing(self):
        for pid in (1, os.getpid()):  # init, and the core's parent
            _, out = core({"action": "signal", "pid": pid, "signal": "SIGKILL"})
            self.assertEqual(out["error"]["code"], "FORBIDDEN_TARGET")
        _, out = core({"action": "get", "pid": 4000000})
        self.assertEqual(out["error"]["code"], "NOT_FOUND")

    def test_sort_filter_limit(self):
        _, out = core({"action": "list", "sort": "mem", "order": "desc", "limit": 3})
        rss = [p["rss_kb"] for p in out["processes"]]
        self.assertEqual(rss, sorted(rss, reverse=True))
        _, out = core({"action": "list", "filter": "SLEEP"})
        self.assertIn(self.child.pid, [p["pid"] for p in out["processes"]])

if __name__ == "__main__":
    unittest.main()
