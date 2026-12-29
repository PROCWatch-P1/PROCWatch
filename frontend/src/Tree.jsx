import { STATES } from "./format.js";
import { usePoll } from "./usePoll.js";

function Node({ node, depth }) {
  const label = (
    <>
      <a href={`#/process/${node.pid}`}>{node.name}</a>{" "}
      <span className="muted">
        PID {node.pid} · {STATES[node.state] || node.state}
      </span>
    </>
  );
  if (!node.children.length) return <li className="leaf">{label}</li>;
  return (
    <li>
      <details open={depth < 3}>
        <summary>{label}</summary>
        <ul>
          {node.children.map((c) => (
            <Node key={c.pid} node={c} depth={depth + 1} />
          ))}
        </ul>
      </details>
    </li>
  );
}

export default function Tree() {
  const { data, error, loading, reload } = usePoll("/processes/tree", 0);
  return (
    <>
      <div className="toolbar">
        <button onClick={reload} disabled={loading}>
          Refresh
        </button>
        <span className="muted">Processes whose parent is not visible appear as roots.</span>
      </div>
      {error && <p className="error">{error.message}</p>}
      {!data && loading && <p className="muted">Building the tree…</p>}
      {data && (
        <ul className="card tree">
          {data.roots.map((n) => (
            <Node key={n.pid} node={n} depth={0} />
          ))}
        </ul>
      )}
    </>
  );
}
