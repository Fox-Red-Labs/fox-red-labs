#!/usr/bin/env python3
"""One command from a clone to a checked result, on macOS, Linux or Windows.

  macOS, Linux:  ./start.sh mspm0l1306 blink          (start.sh runs this file)
  Windows:       py start.py mspm0l1306 blink         (PowerShell or Command Prompt)

A sparse clone (the one README.md gives) holds only the top-level files. This adds the tool and the
board's notes from the same clone, folders of this repository and no new software, then hands every
argument to tools/frl/start.py (`py start.py --help` lists them). Standard library only, Python 3.9+.
"""
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE / "tools" / "frl" / "start.py"
DIRS = ["tools/frl", "tools/benchmark", "data", "site/data"]
# One file from each folder the tool reads. A sparse copy with tools/frl but no data/ is still unready.
NEEDED = ["tools/frl/start.py", "tools/benchmark/common.py", "data/routes.json", "site/data/code.json",
          "site/data/projects.json"]


def git(*args):
    return subprocess.run(["git", "-C", str(HERE), *args], capture_output=True, text=True)


def board_folder(board):
    """The folder a board id lives in (site/data/code.json maps ids to folders); the id itself otherwise."""
    try:
        code = json.loads((HERE / "site" / "data" / "code.json").read_text(encoding="utf-8"))["boards"]
        return code.get(board, {}).get("folder") or board
    except (OSError, ValueError, KeyError):
        return board


def ready():
    """True when every shared folder the tool reads is on disk."""
    return all((HERE / n).is_file() for n in NEEDED)


def in_repo(path):
    """True when the clone's current commit holds this path, on disk or not."""
    return git("cat-file", "-e", f"HEAD:{path}").returncode == 0


def is_sparse():
    try:
        return git("sparse-checkout", "list").returncode == 0
    except OSError:
        return False


def wanted(argv):
    """The folders this run needs and are not on disk yet: the shared ones, the error guide, this board's tools.
    Checked every run, not once: a second board in the same clone needs its own folder."""
    dirs = []
    if not ready():
        dirs += DIRS
    if not (HERE / "docs" / "frl-errors.md").is_file() and in_repo("docs/frl-errors.md"):
        dirs.append("docs")      # the error guide the tool's messages point at (3.6 MB)
    board = argv[0] if argv and not argv[0].startswith("-") else ""
    if board:
        folder = board_folder(board)
        if folder and not (HERE / folder / "AGENTS.md").is_file() and in_repo(f"{folder}/AGENTS.md"):
            # its tools folder when it has one (the folder's own files come with it), else the folder
            dirs.append(f"{folder}/tools" if in_repo(f"{folder}/tools") else folder)
    return dirs


def add_folders(dirs):
    """Fill a sparse clone; return an exit status, or None when it worked."""
    if not is_sparse():
        print(f"Folders the tool needs are missing from {HERE} ({' '.join(dirs)}). Clone the whole repository, or copy tools/frl beside this file.")
        return 2
    print("This copy holds only part of the repository. Adding the folders the tool needs from it")
    print("(no new software, about 25 MB for the first board, less for the next): " + " ".join(dirs))
    r = subprocess.run(["git", "-C", str(HERE), "sparse-checkout", "add", *dirs])
    if r.returncode != 0:
        print("Could not add them. Run: git sparse-checkout add " + " ".join(dirs))
        return 2
    print()
    return None


def main(argv):
    if sys.version_info < (3, 9):
        print(f"This needs Python 3.9 or later; this is {sys.version.split()[0]}. Install a newer one "
              "(docs/install-routes.md, \"Your computer\").")
        return 2
    # The shared folders are a must. The error guide and the board's notes are fetched when the clone can give
    # them, and never stop a run: a full copy without them (a zip, a trimmed copy) still works.
    if not ready() or is_sparse():
        try:
            dirs = wanted(argv)
        except OSError:          # no git on this computer
            dirs = list(DIRS)
        if dirs:
            status = add_folders(dirs)
            if status is not None and not ready():
                return status
    # A child process, not exec: on Windows os.exec* detaches from the console and loses the exit status.
    return subprocess.call([sys.executable, str(TOOL), *argv])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
