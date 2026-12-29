import { useState } from "react";
import { api } from "./api.js";

export default function Login({ onLogin }) {
  const [form, setForm] = useState({ username: "", password: "" });
  const [error, setError] = useState("");
  const [busy, setBusy] = useState(false);

  async function submit(event) {
    event.preventDefault();
    setBusy(true);
    setError("");
    try {
      onLogin(await api("/auth/login", form));
    } catch (e) {
      setError(e.message);
      setBusy(false);
    }
  }

  const field = (name, label, type) => (
    <label>
      {label}
      <input
        type={type}
        value={form[name]}
        autoComplete={name === "password" ? "current-password" : name}
        required
        onChange={(e) => setForm({ ...form, [name]: e.target.value })}
      />
    </label>
  );

  return (
    <form className="card login" onSubmit={submit}>
      <h1>ProcWatch</h1>
      <p className="muted">Monitor and manage Linux processes from your browser.</p>
      {field("username", "Username", "text")}
      {field("password", "Password", "password")}
      {error && <p className="error">{error}</p>}
      <button className="primary" disabled={busy}>
        {busy ? "Signing in…" : "Sign in"}
      </button>
    </form>
  );
}
