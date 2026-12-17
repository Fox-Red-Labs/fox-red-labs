// Shared by the probe scripts: the connection file for the probe named in FRL_PROBE (or the file named in FRL_CCXML).
const { join } = require("path");
const fs = require("fs"), os = require("os");
module.exports = function ccxmlPath() {
  let ccxml = process.env.FRL_CCXML;
  if (!ccxml) {
    if (!process.env.FRL_PROBE) { console.log("set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>"); process.exit(2); }
    ccxml = join(os.tmpdir(), "frl-f2800137-" + process.env.FRL_PROBE + ".ccxml");
    fs.writeFileSync(ccxml, fs.readFileSync(join(__dirname, "f2800137_xds110.ccxml"), "utf8").replace(/\{SERIAL\}/g, process.env.FRL_PROBE));
  }
  return ccxml;
};
