// The Lab helper (tools/frl/helper.py): a small program on the reader's own computer that runs frl for the page.
// The page only ever talks to 127.0.0.1, sends the pairing code the helper printed, and asks for read-only operations.
export const HELPER = "http://127.0.0.1:8791";

// -> the helper's list of operations, or null when no helper answers (the usual case: nothing is shown then).
export async function helperHello(fetchFn = fetch, ms = 700) {
  try {
    const ctl = new AbortController(), timer = setTimeout(() => ctl.abort(), ms);
    const r = await fetchFn(`${HELPER}/v1/hello`, { signal: ctl.signal }); clearTimeout(timer);
    const j = await r.json();
    return j && j.helper === "frl" && Array.isArray(j.ops) ? j.ops : null;
  } catch (e) { return null; }
}

// -> { ok, message, next, data }: frl's own answer, or the helper's reason for refusing, or that it went away.
export async function helperCall(op, body, code, fetchFn = fetch) {
  if (!/^\d{6}$/.test(code || "")) return { ok: false, message: "Type the six-digit pairing code shown in the terminal where the helper runs.", next: "" };
  try {
    const r = await fetchFn(`${HELPER}/v1/${op}`, { method: "POST", headers: { "Content-Type": "application/json", "X-FRL-Pair": code }, body: JSON.stringify(body || {}) });
    const j = await r.json();
    return { ok: !!j.ok, message: j.message || (j.ok ? "Done." : "The helper gave no reason."), next: j.next || "", data: j.data || {} };
  } catch (e) { return { ok: false, message: "The helper did not answer. Check it is still running in its terminal.", next: "" }; }
}

// The line shown after a helper backup.
export function backupLine(res) {
  if (!res.ok) return res.message + (res.next ? ` Next: ${res.next}` : "");
  return `Backed up with TI's desktop tools: ${res.data.backup || res.message}. Put it back with: frl restore "<that folder>"`;
}
