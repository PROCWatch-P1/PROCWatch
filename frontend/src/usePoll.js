import { useCallback, useEffect, useRef, useState } from "react";
import { api } from "./api.js";

/* Loads `path`, and again every `ms` milliseconds (0 = only on demand). */
export function usePoll(path, ms) {
  const [state, setState] = useState({ data: null, error: null, loading: true });
  const latest = useRef(0);

  const reload = useCallback(async () => {
    if (!path) return;
    const id = ++latest.current;
    setState((s) => ({ ...s, loading: true }));
    try {
      const data = await api(path);
      if (id === latest.current) setState({ data, error: null, loading: false });
    } catch (error) {
      if (id === latest.current) setState((s) => ({ ...s, error, loading: false }));
    }
  }, [path]);

  useEffect(() => {
    setState({ data: null, error: null, loading: true });
    reload();
    if (!ms) return undefined;
    const timer = setInterval(reload, ms);
    return () => clearInterval(timer);
  }, [reload, ms]);

  return { ...state, reload };
}
