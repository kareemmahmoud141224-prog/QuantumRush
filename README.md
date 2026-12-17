# Quantum Rush

Operating Systems Project 

## About the Project

Quantum Rush is a racing simulator written in C using Round-Robin scheduling.

Each car has its own thread, speed, position, and state. The main thread works as the scheduler and gives each car a turn.

The project can run in the terminal or as a graphical game using Raylib.

## Tools Used

- Kali Linux (WSL2)
- Win-KeX
- Nano
- C
- GCC 16.2.0
- GNU Make 4.4.1
- Raylib 6.2.0
- POSIX Threads

## How It Works

The program creates one thread for each car. The scheduler gives each car a turn based on the time quantum.

For example, if the quantum is 2, a car can move for two steps before the next car gets its turn. A car can also finish its turn early if it reaches the finish line or becomes blocked.

The first car to finish is the winner, but the other cars continue racing.

When the race ends or the user stops it, the program joins the created threads and releases the resources.

## Operating Systems Concepts

- Multithreading: Each car runs in a separate thread.
- Round-Robin: Cars take turns in a circular order.
- Dispatcher: Gives the selected car its time quantum.
- Mutex: Protects shared race data.
- Condition variables: Make car threads wait for their turns without busy waiting.
- Thread creation: Uses `pthread_create()`.
- Thread cleanup: Uses `pthread_join()`.

Each car has one of these states:

| State | Meaning |
|---|---|
| WAITING | Waiting for a turn |
| RUNNING | Has the current turn |
| BLOCKED | Temporarily blocked |
| FINISHED | Completed the race |

## Game Features

The user can change the number of cars, names, colors, speeds, distance, quantum, playback speed, and random seed.

The game supports 3 to 8 cars.

The OS monitor shows the active car, ready queue, car states, positions, current step, and remaining quantum.

The scheduling timeline shows the order of the cars and the steps used in each turn.

Game controls:

- Pause and Resume
- One Step
- One Turn
- Stop and Restart
- Race Replay
- Export CSV
- Audio ON/OFF

The game also has a winner announcement, a podium, a quantum comparison screen, and an OS learning mode.

## Bonus Features

- Weather: A separate thread changes the weather between clear, rain, and fog. Rain and fog can reduce car speed.
- Obstacles: Cars become blocked for two scheduling cycle boundaries.
- Boost zones: Cars get a temporary speed increase.
- Random events: Cars can break down, slow down, or get a speed boost.
- Recovery: Blocked cars can return to the race.
- Sound effects: Sounds play during race events when audio is enabled.

## Installation

Install the required packages:

    sudo apt install gcc make pkgconf libraylib-dev libglfw3-dev -y

Check Raylib:

    pkg-config --modversion raylib

Build the project:

    make

Run the game:

    make run

Run the terminal version:

    make cli
    ./build/quantum_cli --reference

Run a race with bonus features:

    ./build/quantum_cli --cars 5 --distance 30 --quantum 2 --bonus

## Testing

The following commands were used to test the project:

    make test
    make asan
    make tsan

| Test | Result |
|---|---|
| Normal race | PASS |
| Different time quantum | PASS |
| Early car completion | PASS |
| Shared data and synchronization | PASS |
| Race termination | PASS |
| Thread cleanup | PASS |
| Invalid configuration | PASS |
| 100 stress test races | PASS |
| Memory testing | PASS |
| Thread safety testing | PASS |

All these tests passed on Kali Linux. No memory errors, memory leaks, or data races were reported during the sanitizer tests.

The graphical interface, race controls, replay, bonus features, sound, winner announcement, and CSV export were also tested.

## Test Results

### Normal Race

We used three cars with speeds 3, 2, and 1.

Distance = 12

Quantum = 2

| Car | Rank | Turns | Position |
|---|---:|---:|---:|
| A | 1 | 2 | 12 |
| B | 2 | 3 | 12 |
| C | 3 | 6 | 12 |

- Winner: A
- Total steps: 22
- Total turns: 11
- Joined threads: 3/3

### Quantum Comparison

We tested the same five cars with the same speeds and distance. All bonus effects were disabled.

| Quantum | Turns | Steps | Winner |
|---:|---:|---:|---|
| 1 | 334 | 334 | APEX |
| 2 | 167 | 334 | APEX |
| 4 | 85 | 334 | APEX |
| 8 | 45 | 334 | APEX |

Increasing the quantum reduced the number of turns, but the total steps stayed the same.

These turns are counted by our scheduler, not by the Linux kernel.

### Bonus Race

We tested five cars with all bonus features enabled and a distance of 100 units.

| Car | Rank | Boosts | Breakdowns |
|---|---:|---:|---:|
| APEX | 1 | 3 | 1 |
| NOVA | 2 | 4 | 3 |
| RIFT | 3 | 2 | 1 |
| ION | 4 | 6 | 3 |
| VOLT | 5 | 4 | 3 |

- Winner: APEX
- Total steps: 336
- Total turns: 172
- Total boosts: 19
- Total breakdowns: 11
- Finished cars: 5/5
- Joined threads: 6/6

Five threads were used for the cars and one thread was used for the weather.

## CSV Files

The program exports three files:

- `race-results.csv`: Race results and car statistics.
- `race-events.csv`: Events during the race.
- `race-turns.csv`: Scheduling history.

We compared the exported results with the results shown in the game, and the values matched.

## Project Files

| File | Description |
|---|---|
| `include/race.h` | Structures and function declarations |
| `src/race.c` | Race engine, threads, and scheduler |
| `src/cli.c` | Terminal version |
| `src/gui.c` | Graphics and sound |
| `tests/test_race.c` | Automated tests |
| `Makefile` | Build and test commands |
| `README.md` | Project information |

The evidence folder contains test logs and screenshots from the project running on Kali Linux.

The docs folder is used for project documentation.
