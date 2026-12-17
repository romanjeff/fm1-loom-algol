# The installer site

An unofficial fork of [LOOM-8 by Charles Vestal](https://github.com/charlesvestal/fm1-loom). This folder is the whole site:
plain files, no build step, no outside hosts. `releases.json` offers release 1.0 of all three builds (source: tag `algol-1.0`).

| File | What it is |
|---|---|
| `index.html`, `site.css`, `js/page.js` | the installer page |
| `releases.json` | the list that drives it |
| `js/gate.js` | who may be updated and when; the guard that lets only identity questions out until an update starts |
| `js/installer.js` | install, Finish update, Repair sounds; the test of an update loader nobody knows |
| `js/apphead.js` | the head of the program in a package: its length |
| `js/releases.js` | the checks on the list and its files |
| `js/backupfile.js` | the check of an M-Flasher backup |
| `js/lib/` | `fm1ota.js`, `fm1pkg.js`, `fm1ports.js`: fm1-base `72e48cb`, unmodified (it has the Linux fix `a274e2c`). `loom_samples.js`: this fork's, unmodified |
| `firmware/` | the packages, resources and sound banks `releases.json` names |
| `backup/` | the projects backup pages, made by `tools/make_backup_pages.mjs` from fm1-base's page |
| `words/` | the words files the FM-1's screen reader loads (below, step 4). All three 1.0 builds use `5e0783a861.json` |
| `recovery.html`, `credits.html`, `licenses/`, `fonts/` | |

## Look at it, test it

    python -m http.server 8000          # in this folder, then open http://localhost:8000
    node tests/site_test.mjs            # the rules, against a simulated FM-1 (seconds)
    node tests/release_test.mjs [OLDER.fwsc]   # the files in firmware/, installed on a simulated FM-1 (over OLDER, if given)
    node tests/browser.mjs OUT_DIR      # the real pages in headless Chrome, with pictures, under /fm1-loom-algol/ as on
                                        # GitHub Pages (a few minutes)

## Put a release in

1. Put its package, resources and bank in `firmware/`.
2. Fill in its entry in `releases.json` and set `status` to `"ready"`. Any missing or wrong field keeps Install off.

| Field | Value |
|---|---|
| `version` | what people see: `"1.0"` |
| `identity` | the release build's whole identity: `FM-1_83`, `FM-1_84` or `FM-1_86` and six digits, not all zero |
| `projectFormat` | `PROJ_FORMAT` in `app/app.h` |
| `package`, `resources`, `bank` | `url` (`firmware/...`), `size` in bytes, `sha256` |
| `source` | an https link to the exact source of that package |
| `words` | the words file of that build, `words/....json`: the name is in its `app/build/gen/ann_words.h` |

3. Move the entry it replaces to `previous`, and keep its files: Repair sounds and the older-projects warning need them.
   An update that was started with it can be finished with the new one.
4. Copy the words file from `app/web/words/` of the released source to `words/`. Never delete an old one: units in use point
   at it. This site's address is built into the firmware (`app/words.tsv`, "# url:"), so it can't change later.
5. Run the three tests. The page also checks each file's contents, so a bank from the wrong build is refused even if its size and
   SHA-256 are right.

## Finish update: how it knows the loader

An FM-1 in update mode answers `ota-FM-1_900` whichever felucca-bsp firmware put it there, and can't say what it ran. Two
things stand in for that:

- **The user is asked** what it ran, every time, also when this browser remembers an update: that may have been another
  FM-1. 015 needs the backup file, as a first install does. 016, another firmware or "not sure" stops.
  With one of these builds, the note about M-VAVE's factory settings has to be ticked: some builds from before 1.0 left them alone.
- **The loader is tested.** It gets the first 1 KiB of our package and the head of its program, changed to say it is 4 KiB
  longer than our slot. Our loader refuses that before it erases anything. Another one asks for more, gets no answer, and
  the page stops. If a later build's slot or loader changes, `js/apphead.js` (`SLOT`) and this test must follow.

**Tried against the simulation only.** Still to be tried on a real FM-1: one of ours cut while writing, and one waiting in
another felucca-bsp firmware's loader. When that is done, change the notes at the top of `index.html` and `recovery.html`.

If the firmware's bank layout changes, copy `app/web/samples/loom_samples.js` from the released source again.
