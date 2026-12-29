// Digital Lab power tab. Only the native terminal process can start capture.
// Saved reports contribute JSON data only. Never execute a selected file.
export function powerTab() {
  const tabs = document.getElementById("dbg-tabs");
  tabs.style.scrollMarginTop = "88px";
  const button = document.createElement("button");
  button.type = "button";
  button.id = "dt-power";
  button.dataset.dt = "power";
  button.textContent = "Power";
  button.setAttribute("role", "tab");
  button.setAttribute("aria-controls", "p-power");
  tabs.append(button);
  const pane = document.createElement("div");
  pane.id = "p-power";
  pane.hidden = true;
  pane.className = "dbg-pane";
  pane.setAttribute("role", "tabpanel");
  pane.setAttribute("aria-labelledby", button.id);
  tabs.parentNode.append(pane);
  const status = document.createElement("p");
  status.className = "small";
  status.setAttribute("role", "status");
  status.textContent = "Open one or more saved power workbench reports to inspect and compare runs. Files stay on this computer.";
  const label = document.createElement("label");
  label.textContent = "Open power reports ";
  const files = document.createElement("input");
  files.type = "file";
  files.accept = ".html";
  files.multiple = true;
  files.style.maxWidth = "100%";
  label.append(files);
  const frame = document.createElement("iframe");
  frame.title = "Current and energy";
  frame.style.cssText = "display:block;width:100%;border:0;height:850px;margin-top:12px";
  frame.hidden = true;
  pane.append(label, status, frame);
  const error = (e) => { status.textContent = "Power view unavailable. " + e.message; };
  frame.onload = () => {
    const doc = frame.contentDocument;
    if (!doc?.querySelector("#chart")) return;
    const observer = new ResizeObserver(() => {
      frame.style.height = Math.ceil(doc.body.getBoundingClientRect().height + 4) + "px";
    });
    observer.observe(doc.body);
    frame.contentWindow.addEventListener("pagehide", () => observer.disconnect(), { once: true });
  };
  async function render(session) {
    const response = await fetch("power-view.txt");
    if (!response.ok) throw Error("Missing power view.");
    const data = JSON.stringify(session).replaceAll("<", "\\u003c");
    frame.srcdoc = (await response.text()).replace("__SOURCES__", () => data);
    frame.hidden = false;
    status.textContent = session.live === "TMDS62LEVM" ? "Live board session · INA228 monitors on the AM62L evaluation module" :
      session.live ? "Native EnergyTrace capture. Leave the USB connection to the terminal." :
      "Saved recordings. The board picker does not change the source of a measurement.";
  }
  files.onchange = async () => {
    if (!files.files.length) return;
    try {
      const records = [];
      for (const file of files.files) {
        const text = await file.text();
        const block = text.match(/<script type="application\/json" id="data">([\s\S]*?)<\/script>/);
        if (!block) throw Error("Choose an exported power workbench HTML report.");
        const saved = JSON.parse(block[1]);
        for (const r of saved.records) {
          if (typeof r.name !== "string" || !Array.isArray(r.samples) || !r.samples.length ||
              !r.samples.every(Number.isFinite)) throw Error("Incomplete recording.");
          if (r.source === "ina228") {
            if (!Array.isArray(r.edges) || r.edges.length !== r.samples.length+1 || r.edges[0] !== 0 ||
                !r.edges.every((v,i) => Number.isFinite(v) && (!i || v > r.edges[i-1])) ||
                !Array.isArray(r.voltage) || !r.voltage.every(Number.isFinite) ||
                r.voltage.length !== r.samples.length || !Number.isFinite(r.sampleMeanMW))
              throw Error("Missing rail timing or voltage.");
          } else if (r.edges || r.voltage || !Number.isFinite(r.step) || r.step <= 0 ||
                     !Number.isFinite(r.volts) || r.volts <= 0) throw Error("Incomplete recording.");
          records.push(r);
        }
      }
      if (!records.length) throw Error("No recordings in the selected reports.");
      await render({ records });
    } catch (e) { error(e); }
  };
  const token = location.hash.match(/^#(?:power|radio)=([a-zA-Z0-9_-]{32})$/);
  if (token && location.hostname === "127.0.0.1") {
    label.hidden = true;
    status.textContent = "Loading local Power session…";
    fetch("/" + token[1] + "/session", { cache: "no-store" }).then(res => {
      if (!res.ok) throw Error("Reopen the local address printed by the terminal.");
      return res.json();
    }).then(render).catch(error);
  }
  const open = () => {
    if (location.hash !== "#power" && !(token && location.hash.startsWith("#power="))) return;
    button.click();
    tabs.scrollIntoView({ block: "start", behavior: "instant" });
  };
  window.addEventListener("hashchange", open);
  return open;
}
