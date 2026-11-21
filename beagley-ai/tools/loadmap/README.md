# Load map tools for the BeagleY-AI

Record where a running camera game puts its work on the AM67A: per-core A53 time, each game thread and the core it ran on, C7x and main R5F load, GPU use, interrupts, memory, temperature, and the time of every frame. Results: the load map and the placement runs.

| File | Runs on | Does |
|---|---|---|
| `run.sh LABEL [SECONDS] [PLACEMENT]` | board | One run of Pop the Bubbles on the TV with every recorder. Stops the menu, restores it after. Stops the game at 87 C. |
| `sweep.sh SECONDS ROUNDS PLACEMENT...` | board | Runs the placements in rotation, with a cool-down wait between runs. |
| `frame_run.py` | board | Starts the game unchanged and times every frame push. |
| `sample.py` | board | One JSON line a second from `/proc`, the GPU driver's status file and the thermal zones. |
| `c7xload.cpp` | board | Remote-core load once a second from the vision firmware's counters. `run.sh` builds it with the image's own compiler. |
| `disp_leak.py` | board | Pushes plain frames through the game's display for 10 s and prints the process's memory, to check the display is taking frames. |
| `summarize.py RUN_DIR...` | anywhere | Turns run folders into numbers; writes `summary.json` in each. |

Placements: `none` (the scheduler decides), `pin` (each process whole on one core), `own` (each heavy thread alone on a core, helper threads on cores 0 and 1), `ownhouse` (as `own`, with every other task and movable interrupt on cores 0 and 1).

## Use

    scp run.sh sweep.sh frame_run.py sample.py c7xload.cpp root@<board address>:/root/frl/loadmap/
    ssh root@<board address> 'cd /root/frl/loadmap && sh run.sh baseline 100 none'
    scp -r root@<board address>:/root/frl/loadmap/out/baseline .
    python3 summarize.py baseline

## Gotchas

| Symptom | Cause, fix |
|---|---|
| Free memory falls about 40 MB a second and the board stops answering logins | The menu still held the display, so the game's display sink refused every frame and they piled up. Confirm the menu process is gone before the game starts; `disp_leak.py` shows it in 10 s. |
| Two games start | The pose loop is a spawned process that imports the main script again. `frame_run.py` keeps its start under a main guard. |
| The run stops with "heat cut-off" | The hottest zone reached 87 C. The board has no heatsink; let it cool or fit one. |
| No C7x numbers | The C7x cores and the main R5F must be running; `run.sh` calls `hub/dsp-ondemand.sh start` when it exists. |

Live camera pictures are never saved by any of these.
