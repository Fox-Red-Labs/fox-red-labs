// Imported logs only. No Web Bluetooth access or radio control.
export function wirelessTab() {
  const tabs = document.getElementById("dbg-tabs");
  const button = document.createElement("button");
  button.type = "button";
  button.id = "dt-radio";
  button.dataset.dt = "radio";
  button.textContent = "Wireless";
  button.setAttribute("role", "tab");
  button.setAttribute("aria-controls", "p-radio");
  const pane = document.createElement("div");
  pane.className = "dbg-pane";
  pane.id = "p-radio";
  pane.hidden = true;
  pane.setAttribute("role", "tabpanel");
  pane.setAttribute("aria-labelledby", button.id);
  tabs.append(button);
  tabs.parentNode.append(pane);
  button.addEventListener("click", async () => {
    if (pane.firstChild) return;
    pane.textContent = "Loading radio recordings…";
    try {
      const template = await fetch("radio-view.txt");
      if (!template.ok) throw Error("Missing radio view");
      const token = location.hash.match(/^#(?:radio|power)=([a-zA-Z0-9_-]{32})$/);
      let logs = {};
      if (token && location.hostname === "127.0.0.1") {
        const response = await fetch("/" + token[1] + "/radio", {cache:"no-store"});
        if (response.ok) logs = await response.json();
      }
      const frame = document.createElement("iframe");
      frame.title = "Bluetooth channel and delivery analysis";
      frame.style.cssText = "display:block;width:100%;border:0;height:900px";
      frame.onload = () => {
        const doc = frame.contentDocument;
        const observer = new ResizeObserver(() => {
          frame.style.height = Math.ceil(doc.body.getBoundingClientRect().height + 5) + "px";
        });
        observer.observe(doc.body);
      };
      frame.srcdoc = (await template.text()).replace("__RADIO__", () =>
        JSON.stringify(logs).replaceAll("<", "\\u003c"));
      pane.replaceChildren(frame);
    } catch (error) { pane.textContent = error.message; }
  });
  return () => {
    if (!/^#radio(?:=|$)/.test(location.hash)) return;
    button.click();
    tabs.scrollIntoView({block:"start"});
  };
}
