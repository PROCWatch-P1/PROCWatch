import { usePoll } from "./usePoll.js";

export default function Audit() {
  const { data, error, loading } = usePoll("/audit", 0);
  return (
    <>
      <h2>Admin activity</h2>
      {error && <p className="error">{error.message}</p>}
      {!data && loading && <p className="muted">Loading…</p>}
      {data && !data.entries.length && <p className="muted">No actions yet.</p>}
      {!!data?.entries.length && (
        <div className="scroll">
          <table>
            <thead>
              <tr>
                <th>Time</th>
                <th>User</th>
                <th>Action</th>
                <th>PID</th>
                <th>Result</th>
              </tr>
            </thead>
            <tbody>
              {data.entries.map((e) => (
                <tr key={e.id}>
                  <td>{new Date(e.created_at).toLocaleString()}</td>
                  <td>{e.username}</td>
                  <td>{e.action}</td>
                  <td>{e.pid}</td>
                  <td>{e.result}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </>
  );
}
