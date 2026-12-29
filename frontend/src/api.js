export function session() {
  try {
    return JSON.parse(sessionStorage.getItem("procwatch"));
  } catch {
    return null;
  }
}

export function setSession(value) {
  if (value) sessionStorage.setItem("procwatch", JSON.stringify(value));
  else sessionStorage.removeItem("procwatch");
}

export async function api(path, body) {
  const token = session()?.token;
  let reply;
  try {
    reply = await fetch(`/api${path}`, {
      method: body ? "POST" : "GET",
      headers: {
        ...(body && { "Content-Type": "application/json" }),
        ...(token && { Authorization: `Bearer ${token}` }),
      },
      body: body && JSON.stringify(body),
    });
  } catch {
    throw new Error("Cannot reach the server");
  }
  const data = await reply.json().catch(() => null);
  if (!reply.ok) {
    if (reply.status === 401 && token) window.dispatchEvent(new Event("signout"));
    const error = new Error(data?.error?.message || `Request failed (${reply.status})`);
    error.code = data?.error?.code;
    throw error;
  }
  return data;
}
