# How to contribute: post a build, report a failure, send a change

Three routes: post a build in [Show and tell](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/show-and-tell), report a failure with one of the three [forms](#report-a-failure-a-build-or-a-prompt), or send a change by [pull request](#send-a-change-by-pull-request). Terms: [vocab](vocab.md). You need a GitHub account.

## Post what you built

Open [Show and tell](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/show-and-tell) and start a new discussion. A post has four parts:

1. **What you built or ported.** A line or two, and the project it started from.
2. **What it runs on.** The kit (its board id is the folder name), and the SDK or tool version.
3. **A photo, a clip or a log.** Something that shows it running.
4. **Anything that did not work.** The most useful part. Write "nothing" if all of it worked.

The board id is the folder name, such as `mspm0g3507` or `cc2340r5`; the list is `data/board-ids.json` and `data/boards.csv`. A post with all four parts can be repeated by the next person. Questions go in [Q&A](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/q-a).

Show and tell is a free-form post. The "Share a project" form below is the other door: it adds a row to the project's page under "Community reports". Using both is fine.

## What you get back

- **Credit that stays.** When a post or report leads to a fix, the fix is written into the board's `FAQ.md` or `AGENTS.md` with your GitHub handle. A merged pull request is named in its folder's README and on the Community page. Write "anonymous" in the post to opt out.
- **A place on the site.** Reports filed through the forms below show on the Community page, and on the project's page when they name a project, under "Community reports", in your words, apart from the lab's measured numbers.

## Report a failure, a build or a prompt

Three forms on the repository's Issues tab take a report; each becomes a row on the page it is about, marked as yours. Blank issues are off, so the forms are the way in.

| Form | When | What it asks | What becomes of it |
|---|---|---|---|
| **Report a problem** | A step failed | The step, the exact error text pasted (not retyped), your machine and versions, what you tried | Listed on the page as reported; once it is repeated on the bench the fix goes on the page and the row says fixed |
| **Share a project** | You followed a recipe on your own board | Board and revision, project, your machine and tool versions, one proof (photo, log or measurement), what did not work | A row under "Community reports" on that project's page |
| **A prompt that worked** | Your AI assistant did the job from words you typed | The prompt exactly as typed, the assistant and versions, what it produced and how you checked | A row in `data/community/reports.csv`, credited if you want |

Every project page links the three forms prefilled with that page's board and project. The rows live in `data/community/reports.csv` (`data/community/README.md` has the columns and the status words); `tools/community/issue_to_row.py` writes them from the issue, so nothing is retyped. Measurements made in this repo stay in `data/results/`; a report is never shown as one of them.

## Send a change by pull request

Fork the repository, make a branch, change the source (a data file, a Markdown page or code), commit with a sign-off (`git commit -s`, see [Sign-off](#sign-off)), and open a pull request. Say in the pull request which board you ran it on and which version. The sections below say what to change for each kind of work. Leave the pages under `site/` as they are: they are rebuilt from the sources when your change is taken in.

Keep a pull request to one thing: one port, one fix or one board. For anything larger than a fix, open a discussion first, so nobody builds something the repository cannot take.

What happens after you open it:

1. **Checks run.** On a first pull request GitHub holds them until the lab approves the run. `Action required` there means waiting, not failed.
2. **The lab reads every line** and replies on the pull request with what has to change and what is only a suggestion. Your board results are not run again here; they are shown as yours.
3. **It goes into the lab's notebook** under your name and sign-off. This repository is a copy built from that private notebook (`.export-source` names the commit), so this step keeps your change in every later copy.
4. **It is merged here**, with your commit under your name. An update from the notebook follows and rebuilds the generated pages.

If you cannot run the tests (they need Python 3.12 or newer), say so in the pull request. The checks run them on Linux.

A pull request the repository cannot take is closed with the reason. A fork takes an update by rebasing on the newest copy.

A port that changes another project's code (a Zephyr board, an ESPHome platform, a MicroPython port) is best sent to that project as well. Each port's entry on [ports.md](ports.md) carries an Upstream line saying whether that happened; a pull request that updates it with the link is welcome.

## Fix a page

Every site page is generated from a data file or a Markdown page; the HTML is never edited by hand. Change the source and send that; the page is rebuilt from it. Project pages come from `site/data/projects.json`, port entries from `site/data/ports.json`, and board pages from `site/data/boards/<board id>.json`. If you cannot find the source, ask in [Q&A](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/q-a) and name the page and the sentence. The writing rules are in `docs/writing-for-ai-search.md`: lead with the answer, exact errors in backticks, versions and dates, which machine, no marketing words.

## Add a number

Send a measured number with the Share a project form: give the value, its unit and how you measured it. A single run is fine. It shows under Community reports with your handle, as your number, apart from the lab's own.

`data/results/<board>.csv` holds only what ran on the lab's bench. For a new board or demo that you send as a pull request, put your rows in a results file inside your own folder (the columns are in `data/README.md`), with the source file for each and how it was checked.

## Improve a board's AGENTS.md

Each board folder has an `AGENTS.md`, the file a reader copies into their own project so their AI assistant starts with what the runs showed. One rule: every line cites a run (a file in that folder or a row in the results store). A pull request that adds a line needs the run behind it.

## Add a board

A folder named by its id in `data/boards.csv`, with a `README.md`, an `AGENTS.md` where every line cites a run, a `FAQ.md` with exact error text, and your rows in a results file inside that folder ([Add a number](#add-a-number)). A file a second board would copy unchanged goes in `portability/` or `third-party/`.

## Add a board drawing

A board page opens with a drawn 3D picture of the board when `data/boardviz/<id>.json` exists. The picture is a table of parts in millimeters, taken from the top-down drawing in the kit's user guide; nothing is modelled in a 3D program.

1. Copy the table of a board with a similar shape (`data/boardviz/mspm0g3507.json` for a LaunchPad kit, `data/boardviz/beagley-ai.json` for a Linux board). Name the file by the board's id and set `id` to the same word, `board` to the board's name, and `source` to the drawing or photo the positions came from.
2. Set `size` to the board's width and height in millimeters and `holes` to the mounting holes (x, y, diameter), then place the parts. Positions are in millimeters from the bottom-left corner, x to the right, y up, `rot` in degrees counterclockwise. A part with an `id` needs a `label`, a `title` and one line of `text`; `key: true` shows the label without a tap. A header carries its silkscreen pin names.
   The part types: `qfp`, `qfn`, `soic`, `sop`, `tssop`, `sot23`, `sot223`, `chip` (a two-pad part), `led`, `rgbled`, `crystal`, `xtalbox`, `tantalum`, `bigcap`, `header`, `femaleheader`, `ringheader`, `boxheader`, `fpc`, `hdconn`, `jumper2`, `button`, `tact`, `slideswitch`, `dipswitch`, `microusb`, `usbc`, `usbplug`, `barrel`, `jack35`, `sma`, `terminal`, `standoff`, `ring`, `glass` and `lcd` (screens), `buzzer`, `speaker`, `mic`. Draw a part the list lacks (a card cage, a shield can, an Ethernet jack) as a `block` with `w`, `h` and `d`, and name it in `source`.
3. `python3 tools/boardviz/pads_from_drawing.py <drawing.png> --crop x0 y0 x1 y1 --scale <pixels per mm> --out parts.json` finds the small two-pad parts from the drawing (it needs `numpy` and `Pillow`). Paste its output in as the table's `decor`.
4. Look at it: run `python3 -m http.server 8000` in the repository's top folder and open `http://localhost:8000/tools/boardviz/dev.html?board=<id>`. Reload after each change. For an animated build in `data/boardviz/scenes/`, open `tools/boardviz/dev-scene.html?scene=<name>` the same way.
5. `python3 tools/boardviz/check.py` must print OK. It checks part types, that every part sits on the board, and that the id is a board with a results file or a part in `data/parts.json`. For a board this repository does not hold, the check names that one problem: send the drawing anyway and say so in the pull request.

Say in the pull request which drawing or photo the positions came from. Use the public user guide or your own photo, never design files.

## Add a demo

Upstream code goes into `third-party/<project>/` with its `SOURCE.md`. Your own code goes into `ports/<project>/`; a port of another project keeps that project's license in its folder and says what was changed. Numbers go in a results file inside your own folder ([Add a number](#add-a-number)). Add an entry in `site/data/ports.json` or `site/data/projects.json` and open a pull request as described above.

## Rules this repo follows

- Public sources only. Nothing from inside any company.
- Facts about other vendors' products, or nothing. No trash talk.
- Trademarks as adjectives ("LaunchPad development kit"), never as nouns.
- No invented history, users or testimonials.
- Say "builds", "flashes", "runs" or "verified", whichever happened. Not run is not working.

## Sign-off

Every commit carries a Developer Certificate of Origin sign-off (`git commit -s`), which adds a `Signed-off-by: Your Name <email>` line. It says you wrote the change or have the right to submit it, and that you agree it is released under this repository's licenses: code under BSD-3-Clause, text, pictures and data under CC BY 4.0 (see LICENSE and NOTICE). The text of the certificate is at https://developercertificate.org/. A pull request without the line is asked for it before review.

If your employer may own what you write (most employment agreements say so for work done on company time or equipment, and some reach further), get your manager's permission before contributing and say so in the pull request in one line ("contributed with the employer's permission"). A contribution that turns out to belong to an employer that did not agree is removed. This applies to everyone, including people who work for a company whose parts appear here.

Attribution stays with you: the credit line on a page or in a report names the person who did the work, in the words they chose, and the licenses require anyone reusing the material to keep that credit.
