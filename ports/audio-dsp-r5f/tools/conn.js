// The connection file ram_run.js opens.
// FRL_CCXML=<your .ccxml> is the target configuration file made in CCStudio for the LP-AM243 XDS110 probe (or exported
// from a debug session). With it unset the script stops here: there is no default probe.
module.exports = function () {
  if (process.env.FRL_CCXML) return process.env.FRL_CCXML;
  console.log("set FRL_CCXML=<connection file>"); process.exit(2);
};
