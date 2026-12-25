# Operating-System

## Introduction

This project simulates:

- **Traditional Round Robin** (does not take CPU utilization into account)
- **Dynamic Round Robin** (takes CPU utilization into account)

CPU utilization here means that Round Robin now pays attention to the CPU usage of a **process**, as the assignment requires:

> "Once the quantum expires, obtain the CPU usage and increase or decrease the quantum for the next process based on the CPU usage as follows:
>
> * CPU usage < 40%, increase quantum by 20% (this is low CPU utilization)
> * CPU usage between 40-80%, this is acceptable and the quantum remains the same
> * CPU usage > 80%, decrease the quantum by 20% because the CPU utilization is high"

<br>

So the **quantum** changes depending on the level of CPU usage, for example:

| Process | Arrival Time | Burst Time | Type      | CPU Usage |
| :-----: | :----------: | :--------: | :-------: | :-------: |
| P1      | 0 ms         | 300 ms     | CPU-bound | 30%       |
| P2      | 0 ms         | 200 ms     | CPU-bound | 60%       |
| P3      | 0 ms         | 100 ms     | CPU-bound | 90%       |

<br><br>

The answer is as follows:

| Round | Process | Previous Quantum | CPU Usage | Adjustment | New Quantum | Remaining Burst | Time | In Line |
| :---: | :-----: | :--------------: | :-------: | :--------: | :---------: | :-------------: | :--: | :-----: |
| 1 | P1 | 100 | 30% | Increase q | 120 | 200 | 0 | P2, P3, P1 |
| 2 | P2 | 120 | 60% | Acceptable | 120 | 80 | 100 | P3, P1, P2 |
| 3 | P3 | 120 | 90% | Decrease q | 96 | 0 | 220 | P1, P2 |
| 4 | P1 | 96 | 30% | Increase q | 115.2 | 104 | 320 | P2, P1 |
| 5 | P2 | 115.2 | 60% | Acceptable | 115.2 | 0 | 416 | P1 |
| 6 | P1 | 115.2 | 30% | Increase q | 138.24 | 0 | 496 | - |

<br>

Solving it is almost the same as Traditional RR (the one from the midterm exam), except that the **quantum** value changes depending on **CPU Usage**. Notice that in Round 1 the **quantum** changes to 120. Why? Because its **CPU Utilization** is 30%, and the rule says "*CPU usage < 40%, increase quantum by 20% (this is low CPU utilization)*". So 100 + (20% * 100) = 120.

If:

* **CPU usage < 40% (q = quantum)**: q_new = q + (20% * q)
* **CPU usage between 40-80%**: q_new = q
* **CPU usage > 80%**: q_new = q - (20% * q)

<br>
<br>

## How to Use

First, build the program:

```bash
gcc -std=c11 -O2 -Wall -Wextra -Isrc -o scheduler src/*.c -lm
```

Or use `make`:

```bash
make
```

On Windows, the same sources build with MSVC:

```bat
cl /std:c11 /O2 /Isrc src\*.c /Fe:scheduler.exe
```

The application is used as follows (this is an example; use `scheduler.exe` on Windows):

<br>

**./scheduler --quantum 100 --utils 30,60,90 --proc P1=300 --proc P2=200 --proc P3=100**

<br>

Explanation:

* **scheduler**: the compiled program
* **--quantum 100**: set the quantum value
* **--utils 30,60,90**: these are the CPU Utilization values, so P1 gets 30%, P2 gets 60%, and P3 gets 90%
* **--proc**: this creates a **Process**, so "--proc P1=300" means P1 has a burst time of 300
* **--proc P3=100,60/50**: this is for an I/O-bound process, so the part after `/` is the I/O burst. While a process waits for its I/O, the CPU is used by another process. Two CPU bursts (100 & 60) cannot exist without one I/O burst (50) between them.

<br>

Other options:

* **--speed 100**: simulated milliseconds per real second for the live animation (default 100; 0 disables the animation). The animation only appears in an interactive terminal.
* When run without arguments, the program uses the defaults: quantum 100, utilization cycle 30,60,90,30,60,90,30, and processes P1=200, P2=40,30/80, P3=100,50/50.

<br>

The program runs both schedulers on the same workload and prints the per-round table, the per-process metrics (CT, TAT, CPU, I/O, WT), and a comparison between Dynamic RR and Traditional RR.

<br>

## Project Structure

The program is split into modules under `src/`, one responsibility per file:

| File | Responsibility |
| --- | --- |
| `src/main.c` | Command line options and program flow |
| `src/process.c`, `src/process.h` | Process and number-list parsing |
| `src/scheduler.c`, `src/scheduler.h` | Round Robin engine (Traditional and Dynamic) |
| `src/liveview.c`, `src/liveview.h` | Live terminal animation |
| `src/report.c`, `src/report.h` | Per-round tables, metrics, and comparison report |
| `src/platform.c`, `src/platform.h` | OS-specific console, sleep, and TTY helpers |
| `src/util.c`, `src/util.h` | Rounding, formatting, math, and memory helpers |

`main.c` parses the input, runs `simulate()` from the scheduler module, and passes the resulting `Result` to the report module. The live animation is optional: the scheduler calls `liveview_draw()` through a `SimConfig.view` callback only when stdout is an interactive terminal and `--speed` is not 0.

<br>

## Future Work

There are still things that need to be improved, such as:

* arrival time cannot be added yet
* whether this matches what was requested (we will ask next week)

After it has been checked and is correct, we will continue with the video.
