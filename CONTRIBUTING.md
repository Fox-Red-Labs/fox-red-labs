# Contributing

Three routes: post a build in [Show and tell](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/show-and-tell), report a failure with one of the [report forms](https://github.com/Fox-Red-Labs/fox-red-labs/issues/new/choose), or send a change by pull request.

To post a build, give all four parts:

1. **What it is.** One or two lines, and the project it started from.
2. **Where it runs.** The board id and the SDK or tool version.
3. **A photo, a clip or a log.** Something that shows it running.
4. **What did not work.** Or “nothing” if all of it worked.

A post with all four parts can be repeated by the next person. An accepted fix is written into the board's `FAQ.md` or `AGENTS.md` with your GitHub handle. Questions go in [Q&A](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/q-a).

The guide is [docs/how-to-contribute.md](docs/how-to-contribute.md): how to post, the three report forms (Report a problem, Share a project, A prompt that worked), what becomes of a report, how to send a pull request, add a demo or a board, fix a page, add a number, and the rules this repo holds itself to.

This repository is a copy built from a private lab notebook; `.export-source` names the notebook commit it came from, and each update lands here as one commit. A pull request is read line by line, applied to the notebook under your name and sign-off, then merged here with your commit, so a later update keeps it. Your measured numbers go in a results file inside your own folder, not in `data/results/`, which holds only the lab's own runs. Fixes you send to the projects the ports came from (Zephyr, ESPHome, MicroPython and the rest) are welcome too: each port's page says whether its change has been sent upstream.

Every commit is signed off (`git commit -s`, the Developer Certificate of Origin); if your employer may own your work, get permission first and say so in the pull request. Details in the guide.

To run the tests: `python3 -m pip install -r requirements.txt` (Python 3.12 or newer), then `bash tools/run_tests.sh`.
