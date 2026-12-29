import { useEffect, useState } from "react";
import { session, setSession } from "./api.js";
import Audit from "./Audit.jsx";
import Detail from "./Detail.jsx";
import Login from "./Login.jsx";
import Processes from "./Processes.jsx";
import Tree from "./Tree.jsx";

export default function App() {
  const [user, setUser] = useState(session);
  const [route, setRoute] = useState(window.location.hash);

  useEffect(() => {
    const onHash = () => setRoute(window.location.hash);
    const onSignOut = () => {
      setSession(null);
      setUser(null);
    };
    window.addEventListener("hashchange", onHash);
    window.addEventListener("signout", onSignOut);
    return () => {
      window.removeEventListener("hashchange", onHash);
      window.removeEventListener("signout", onSignOut);
    };
  }, []);

  if (!user)
    return (
      <Login
        onLogin={(u) => {
          setSession(u);
          setUser(u);
        }}
      />
    );

  const [, page = "", pid] = route.split("/");
  const isAdmin = user.role === "admin";
  let screen = <Processes />;
  if (page === "tree") screen = <Tree />;
  if (page === "process" && /^\d+$/.test(pid)) screen = <Detail key={pid} pid={pid} isAdmin={isAdmin} />;
  if (page === "audit" && isAdmin) screen = <Audit />;

  const link = (href, name, active) => (
    <a href={href} className={active ? "active" : ""}>
      {name}
    </a>
  );

  return (
    <>
      <header>
        <strong>ProcWatch</strong>
        <nav>
          {link("#/", "Processes", page === "")}
          {link("#/tree", "Tree", page === "tree")}
          {isAdmin && link("#/audit", "Activity", page === "audit")}
        </nav>
        <span className="who">
          {user.username} ({user.role})
          <button onClick={() => window.dispatchEvent(new Event("signout"))}>Sign out</button>
        </span>
      </header>
      <main>{screen}</main>
    </>
  );
}
