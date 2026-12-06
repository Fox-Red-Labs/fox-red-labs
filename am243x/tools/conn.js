// The connection file the LP-AM243x scripts in this folder open.
// FRL_CCXML=<your .ccxml> is used as it is. Otherwise FRL_PROBE=<probe serial> (the XDS110 serial number, as CCStudio or
// `xdsdfu -e` lists it) fills the template tools/frl/ccxml/am243x_xds110.ccxml into a temporary file. With neither set the
// script stops here: there is no default probe.
const fs = require("fs"), os = require("os"), { join } = require("path");
module.exports = function () {
  if (process.env.FRL_CCXML) return process.env.FRL_CCXML;
  let probe = process.env.FRL_PROBE || process.env.AM243X_SERIAL;  // AM243X_SERIAL: the older name, still read
  if (!probe) {  // a bench may name its own probe in the git-ignored settings file (tools/frl/labprobe.py reads the same key)
    try { probe = (JSON.parse(fs.readFileSync(join(__dirname, "../../tools/benchmark/settings.local.json"), "utf8")).lab_probes || {}).am243x; } catch (e) {}
  }
  if (!probe) { console.log("set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>"); process.exit(2); }
  const ccxml = join(fs.mkdtempSync(join(os.tmpdir(), "frl-am243x-")), probe + ".ccxml");   // private folder, not a predictable name
  fs.writeFileSync(ccxml, fs.readFileSync(join(__dirname, "../../tools/frl/ccxml/am243x_xds110.ccxml"), "utf8").replace(/\{SERIAL\}/g, probe));
  return ccxml;
};
