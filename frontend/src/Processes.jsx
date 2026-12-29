import { useMemo, useState } from "react";
import { api, session } from "./api.js";
import { mb, STATES } from "./format.js";
import { usePoll } from "./usePoll.js";

const COLUMNS = [
  ["pid", "PID"],
  ["ppid", "PPID"],
  ["name", "Name"],
  ["state", "State"],
  ["cpu_percent", "CPU %"],
  ["cpu_seconds", "CPU time (s)"],
  ["rss_kb", "Memory"],
  ["threads", "Threads"],
  ["nice", "Nice"],
];

export default function Processes() {
  const [auto, setAuto] = useState(true);
  const [query, setQuery] = useState("");
  const [sort, setSort] = useState({ key: "cpu_percent", desc: true });
  const { data, error, loading, reload } = usePoll("/processes", auto ? 3000 : 0);

  const [notice, setNotice] = useState("");

  async function startDemo() {
    try {
      const { seconds } = await api("/demo/load", {});
      setNotice(`Two cpu_hog processes started. They stop after ${seconds} seconds.`);
      setQuery("cpu_hog");
    } catch (e) {
      setNotice(e.message);
    }
  }

  const rows = useMemo(() => {
    const q = query.trim().toLowerCase();
    const found = (data?.processes || []).filter(
      (p) => !q || p.name.toLowerCase().includes(q) || String(p.pid).includes(q),
    );
    const sign = sort.desc ? -1 : 1;
    return found.sort((a, b) => {
      const x = a[sort.key];
      const y = b[sort.key];
      const order = typeof x === "string" ? x.localeCompare(y) : x - y;
      return sign * order || a.pid - b.pid;
    });
  }, [data, query, sort]);

  const toggle = (key) => setSort((s) => ({ key, desc: s.key === key ? !s.desc : true }));

  return (
    <>
      <div className="toolbar">
        <input
          type="search"
          placeholder="Search by PID or name"
          aria-label="Search by PID or name"
          value={query}
          onChange={(e) => setQuery(e.target.value)}
        />
        <button onClick={reload}>Refresh</button>
        <label className="check">
          <input type="checkbox" checked={auto} onChange={(e) => setAuto(e.target.checked)} />
          Auto-refresh
        </label>
        {session()?.demo && <button onClick={startDemo}>Start demo load</button>}
        {data && <span className="muted">{rows.length} processes</span>}
      </div>
      {notice && <p className="muted">{notice}</p>}
      {error && <p className="error">{error.message}</p>}
      {!data && loading && <p className="muted">Loading processes…</p>}
      {data && (
        <div className="scroll">
          <table>
            <thead>
              <tr>
                {COLUMNS.map(([key, label]) => (
                  <th key={key} aria-sort={sort.key === key ? (sort.desc ? "descending" : "ascending") : "none"}>
                    <button onClick={() => toggle(key)}>
                      {label}
                      {sort.key === key ? (sort.desc ? " ▼" : " ▲") : ""}
                    </button>
                  </th>
                ))}
              </tr>
            </thead>
            <tbody>
              {rows.map((p) => (
                <tr key={p.pid} onClick={() => (window.location.hash = `#/process/${p.pid}`)}>
                  <td>
                    <a href={`#/process/${p.pid}`}>{p.pid}</a>
                  </td>
                  <td>{p.ppid}</td>
                  <td className="name">{p.name}</td>
                  <td>{STATES[p.state] || p.state}</td>
                  <td>{p.cpu_percent.toFixed(1)}</td>
                  <td>{p.cpu_seconds.toFixed(2)}</td>
                  <td>{mb(p.rss_kb)}</td>
                  <td>{p.threads}</td>
                  <td>{p.nice}</td>
                </tr>
              ))}
            </tbody>
          </table>
          {!rows.length && <p className="muted pad">No processes match “{query}”.</p>}
        </div>
      )}
    </>
  );
}
