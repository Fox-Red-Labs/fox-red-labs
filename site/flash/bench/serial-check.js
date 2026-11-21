// What the board said on its serial port, judged against a recipe's check. Pure: no browser API.

// "> message N" lines, counting: at least two, with two different counts.
export function messageCheck(text, message) {
  const lines = text.replace(/\0/g, "").replace(/\r/g, "\n").split("\n").map((l) => l.trim()).filter(Boolean);
  const hits = lines.filter((l) => l.startsWith(`> ${message} `));
  const counts = new Set(hits.map((h) => h.split(" ").pop()));
  return { ok: hits.length >= 2 && counts.size >= 2, hits: hits.length, lines: lines.slice(-4) };
}

// True as soon as the text and byte count read so far settle the check, so the read can stop early.
export function serialEnough(check, text, nbytes) {
  if (check.binary) return nbytes >= (check.minBytes || 1);
  if (check.contains) return text.includes(check.message);
  return messageCheck(text, check.message).ok;
}

// -> { ok, head, detail }: the verdict line and the proof under it, for one read of the port.
export function serialVerdict(check, text, nbytes, what) {
  const lines = text.replace(/\0/g, "").replace(/\r/g, "\n").split("\n").map((l) => l.trim()).filter(Boolean);
  if (check.binary) {
    const ok = nbytes >= (check.minBytes || 1);
    return { ok, head: ok ? `It works: ${what} is logging on its serial port.` : `Written, but ${what} sent ${nbytes ? "too little" : "nothing"} on its serial port.`,
      detail: `${nbytes.toLocaleString("en-US")} bytes of TI's binary log arrived (at least ${check.minBytes} wanted).` };
  }
  if (check.contains) {
    const hit = lines.find((l) => l.includes(check.message));
    return { ok: !!hit, head: hit ? `It works: ${what} runs and prints on its serial port.` : `Written, but the line "${check.message}" did not arrive.`,
      // from the wanted words on: the probe's serial path can still hold the tail of what the program before it printed
      detail: hit ? `Read from the board: ${hit.slice(hit.indexOf(check.message), hit.indexOf(check.message) + 80)}` : (lines.length ? `The port showed: ${lines.slice(-3).join(" | ").slice(0, 160)}` : "Nothing arrived.") };
  }
  const res = messageCheck(text, check.message);
  return { ok: res.ok, head: res.ok ? `It works: the board prints "> ${check.message} N", counting.` : "Written, but the message did not arrive.",
    detail: res.lines.length ? `${res.ok ? "Read from the board" : "The port showed"}: ${res.lines.join(" | ").slice(0, 200)}` : "Nothing arrived." };
}
