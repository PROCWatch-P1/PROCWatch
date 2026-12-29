import { useState } from "react";
import { api } from "./api.js";
import Chart from "./Chart.jsx";
import { mb, STATES } from "./format.js";
import { usePoll } from "./usePoll.js";

export default function Detail({ pid, isAdmin }) {
  const { data: p, error, reload } = usePoll(`/processes/${pid}`, 3000);
  const history = usePoll(p ? `/processes/${pid}/history?start_time=${p.start_time}` : null, 10000);
  const [message, setMessage] = useState(null);
  const [nice, setNice] = useState(10);
  const [busy, setBusy] = useState(false);

  async function act(path, body, done, warning) {
    if (warning && !window.confirm(warning)) return;
    setBusy(true);
    setMessage(null);
    try {
      await api(`/processes/${pid}/${path}`, { ...body, start_time: p.start_time });
      setMessage({ ok: true, text: done });
    } catch (e) {
      setMessage({ ok: false, text: e.message });
    }
    await reload();
    setBusy(false);
  }

  const signal = (name, done, warning) => () => act("signal", { signal: name }, done, warning);
  const gone = error?.code === "NOT_FOUND";
  const samples = history.data?.samples || [];
  const series = (get) => samples.map((s) => ({ time: Date.parse(s.captured_at), value: get(s) }));

  return (
    <>
      <p>
        <a href="#/">← All processes</a>
      </p>
      {message && <p className={message.ok ? "success" : "error"}>{message.text}</p>}
      {gone && <p className="error">Process {pid} no longer exists.</p>}
      {error && !gone && <p className="error">{error.message}</p>}
      {!p && !error && <p className="muted">Loading…</p>}
      {p && !gone && (
        <>
          <section className="card">
            <h2>
              {p.name} <span className="muted">PID {p.pid}</span>
            </h2>
            <dl>
              {[
                ["State", STATES[p.state] || p.state],
                ["Parent PID", p.ppid],
                ["Memory", mb(p.rss_kb)],
                ["CPU time", `${p.cpu_seconds.toFixed(2)} s`],
                ["Threads", p.threads],
                ["Nice", p.nice],
                ["User ID", p.uid],
              ].map(([k, v]) => (
                <div key={k}>
                  <dt>{k}</dt>
                  <dd>{v}</dd>
                </div>
              ))}
            </dl>
          </section>

          {isAdmin ? (
            <section className="card actions">
              <button
                disabled={busy}
                onClick={signal("TERM", "SIGTERM sent.", `Ask ${p.name} (PID ${p.pid}) to terminate?`)}
              >
                Terminate
              </button>
              <button
                disabled={busy}
                className="danger"
                onClick={signal("KILL", "SIGKILL sent.", `Force-kill ${p.name} (PID ${p.pid})? Unsaved work is lost.`)}
              >
                Force kill
              </button>
              <button disabled={busy} onClick={signal("STOP", "Process paused.", `Pause ${p.name} (PID ${p.pid})?`)}>
                Pause
              </button>
              <button disabled={busy} onClick={signal("CONT", "Process resumed.")}>
                Resume
              </button>
              <form
                onSubmit={(e) => {
                  e.preventDefault();
                  act("priority", { nice: Number(nice) }, `Priority set to ${nice}.`);
                }}
              >
                <label>
                  Nice (-20 high, 19 low)
                  <input type="number" min="-20" max="19" required value={nice} onChange={(e) => setNice(e.target.value)} />
                </label>
                <button disabled={busy}>Set priority</button>
              </form>
            </section>
          ) : (
            <p className="muted">Read-only account: only an administrator can control processes.</p>
          )}

          {history.error && <p className="error">{history.error.message}</p>}
          {samples.length ? (
            <div className="charts">
              <Chart title="CPU" unit="%" points={series((s) => s.cpu_percent)} />
              <Chart title="Memory" unit="MB" points={series((s) => s.rss_kb / 1024)} />
            </div>
          ) : (
            <p className="muted">No history yet. Samples are saved every few seconds.</p>
          )}
        </>
      )}
    </>
  );
}
