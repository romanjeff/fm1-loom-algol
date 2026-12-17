// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// backup/algol, backup/nm and backup/jh from upstream's backup page (tools/templates/backup.upstream.html: fm1-base's
// web/backup/index.html, unmodified), filled in as upstream's tools/make_site.py does:   node tools/make_backup_pages.mjs
// One page a build: each talks only to its own build's identity. The sample bank is left out on purpose (EXTRAS empty): a
// backup's bank put back on another build would silence sounds. The bank always comes from the release (Repair sounds).
import fs from "fs";

const at = (f) => new URL(`../${f}`, import.meta.url), read = (f) => fs.readFileSync(at(f), "utf8");
const once = (s, a, b) => { if (s.split(a).length !== 2) throw new Error(`the template must hold this once: ${a}`); return s.replace(a, () => b); };
const ports = read("js/lib/fm1ports.js").replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const CSP = `<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'self' 'unsafe-inline'; font-src 'self'; img-src 'self' data:; connect-src 'none'; base-uri 'none'; form-action 'none'">`;

for (const [id, name, prefix] of [["algol", "Algol", "FM-1_83"], ["nm", "NM-custom build", "FM-1_84"], ["jh", "JH-custom build", "FM-1_86"]]) {
  let h = read("tools/templates/backup.upstream.html");
  const values = {
    NAME: name, ID: prefix, MAGIC: "LM8B", BACKUP_VERSION: "1", BACKUP_VERSION_MIN: "1", EXT: "loom8",     // (app/app.h APP_BACKUP_*)
    HOLDS: "the projects and your own presets",
    EXTRA: `\n  <li>The factory sounds aren't in the backup: they come with each version. If they go missing, use <a href="../../index.html">Repair sounds on the install page</a>.</li>`,
    TERMINAL: `This is <a href="https://github.com/charlesvestal/fm1-base">fm1-base</a>'s backup page by Charles Vestal, used in an unofficial fork of <a href="https://github.com/charlesvestal/fm1-loom">LOOM-8</a>. <a href="../../credits.html">Credits</a>`,
    EXTRAS_JS: "const EXTRAS = [];", PORTS_JS: ports,
  };
  for (const [k, v] of Object.entries(values)) h = h.split(`{{${k}}}`).join(v);
  const left = h.match(/\{\{[A-Z_]+\}\}/g);
  if (left) throw new Error(`not filled in: ${left.join(" ")}`);
  h = once(h, `href="../fonts/fonts.css"`, `href="../../fonts/fonts.css"`);
  h = once(h, `<meta charset="utf-8">`, `<meta charset="utf-8">\n<meta name="robots" content="noindex">\n<link rel="icon" href="data:,">\n${CSP}`);
  fs.mkdirSync(at(`backup/${id}/`), { recursive: true });
  fs.writeFileSync(at(`backup/${id}/index.html`), h);
  console.log(`backup/${id}/index.html  ${name}  ${prefix}`);
}
