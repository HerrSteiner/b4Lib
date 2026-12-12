# b4Lib / rhythm

Version 0.1.0 — external-index rhythmic pattern mapping for Pure Data.
Original implementation inspired by the idea of fitting different pattern lengths
into a common cycle. It does not contain code from mjlib or monorhythm.

## Usage

Put the compiled external and `rhythm-help.pd` in a directory named `b4Lib`
inside a Pd search path. Instantiate:

```
[b4Lib/rhythm 16 1 0 0.6 1 0]
```

The first argument is cycle length in **master ticks**. All following arguments
are pattern values. No arguments defaults to length 16 and pattern `1`; a length
alone defaults to pattern `1`. Each instance has its own state. There is no
internal clock, DSP routine, thread, tempo, or bar concept.

### Inlets / outlets

| Inlet | Input |
|---|---|
| 1 (hot) | Integer master counter; named messages below; a list replaces the pattern |
| 2 (cold) | Cycle length (integer) |
| 3 (cold) | Pattern list (a single number also works) |

| Outlet | Output |
|---|---|
| 1 (left) | Nonzero event value, including negative values and fractional values |
| 2 (middle) | Zero-based pattern step, including rests |
| 3 (right) | Cycle boundary bang |

When multiple outlets fire, their order is **cycle bang, step, event** (Pd's
usual right-to-left convention). Values of zero are rests. No event is sent for
a rest; the middle outlet still reports that step. No output occurs on repeated
identical ticks, or consecutive ticks within the same step. A first input or a
change to another step/cycle evaluates the destination once. No skipped events
are replayed. A first tick emits a cycle bang only if it is exactly at a boundary;
later ticks emit one bang when the observed cycle changes (also on backwards
seeks). An immediate control change clears the history; the next tick evaluates
the destination even if its number is unchanged. No outputs on control messages.

### Mapping

For cycle length L, pattern length N, integer master index i and anchor a:

```
position = floor_mod(i - a, L)
step     = floor(position * N / L)
```

All mapping arithmetic is integer. The j-th step first occurs at tick
`ceil(j * L / N)` relative to the anchor. Nondivisible subdivisions are delayed
by less than one input tick. Choose a high resolution for tuplets; 1680 ticks per
bar divides evenly by 3, 5, 7, 8 and 16. The counter must supply all desired tick
positions; this object cannot schedule events between incoming messages.

| Tick relative to cycle | Step | Example output |
|---:|---:|---:|
| 0 | 0 | 1 |
| 4 | 1 | rest |
| 7 | 2 | 0.6 |
| 10 | 3 | 1 |
| 13 | 4 | rest |
| 16 | 0 (new cycle) | 1 |

### Messages (left inlet)

| Message | Meaning |
|---|---|
| `pattern 1 0 0.5 0 1` | Replace pattern immediately |
| `length 24` | Set cycle length immediately |
| `set 24 1 0 0.5` | Atomically replace length and pattern |
| `nextpattern 1 0 2 0` | Queue a pattern for next forward cycle boundary |
| `nextlength 32` | Queue a new cycle length |
| `next 32 1 0 2` | Atomically queue length and pattern |
| `cancel` | Discard pending configuration |
| `offset 120` | Set absolute cycle anchor to master tick 120 (positive delays the phase) |
| `rotate 1` | Rotate pattern right by one step; negative rotates left |
| `reverse` | Reverse pattern |
| `reset` | Clear tick/step history; preserve pending configuration and anchor |

`nextpattern` and `nextlength` combine into a single pending configuration.
Use `next` if you want to make simultaneous changes that are invalid separately.
A pending configuration activates before any output on a forward cycle crossing,
or on the first tick after creation/reset if that tick is at a cycle boundary.
When changing length, the new cycle starts at the most recent old-cycle boundary
at or before the received tick, so exact boundary changes do not break phase.
Forward jumps activate at that boundary, without replaying intermediate events.
Backwards seeks do not activate the queue. If using a wrapping external counter
instead of a continuously increasing one, send `reset` just before the wrapped
boundary tick if you want queued changes activated there. Do not wrap a counter
in the middle of a longer cycle unless you intend to reposition transport.
Immediate configuration changes (`pattern`, `length`, `set`, `offset`, `rotate`,
`reverse`) discard pending changes and clear tick history. Invalid changes leave
all state intact. Output is snapshotted for the duration of a tick; synchronous
control messages from downstream affect subsequent ticks, not the current event.
Recursive index input during an outlet callback is rejected.

### Limits / numerical choices

- Cycle length: integer 1 through 16,777,216.
- Master index, offset and rotation: integer -16,777,216 through +16,777,216.
- Pattern: 1 through 4096 finite numbers, and no more entries than cycle ticks.
- The index range is intentional for normal Pd32, which cannot represent every
  consecutive integer beyond 2^24. Use periodic transport resets in long sessions.
- Two preallocated pattern banks (~32 KiB total in Pd32) allow a queued pattern
  swap without allocating memory on the clock path.
- The source supports the standard Pd C API and has no external dependencies.

## Normal source build (Linux / macOS / Windows)

Install a C compiler, GNU make, and Pd headers (and Pd import library on Windows).
On Linux, e.g. `sudo apt install build-essential puredata-dev`.
From this source directory:

```sh
git clone https://github.com/pure-data/pd-lib-builder.git
make PDINCLUDEDIR=/path/to/pd/headers
```

On macOS, install Xcode command line tools and find the header with
`find /Applications/Pd.app -name m_pd.h`. Point `PDINCLUDEDIR` to its directory.
To build a universal macOS binary, pd-lib-builder accepts `arch="arm64 x86_64"`.
On Windows use pd-lib-builder with MinGW/MSYS2 and the matching Pd SDK/import lib.
The normal build uses the official `m_pd.h` and does not include `tools/m_pd.h`.
See https://github.com/pure-data/pd-lib-builder for platform-specific options.

For the parent b4Lib repository, put this directory at `b4Lib/rhythm/` and add
`rhythm/rhythm.c` to the parent's `class.sources` (do not duplicate `lib.name`).
Include `rhythm/rhythm-help.pd` in packaging and place the installed binary and
help patch at the top level of the *installed* `b4Lib` directory, not inside a
second `rhythm` directory. This makes `[b4Lib/rhythm]` resolve normally.
No separate license has been assigned; adopt the license of the parent b4Lib
project as appropriate before distributing publicly.

## Prebuilt Linux binaries and verification

Separate ZIPs are provided for Linux AArch64 (64-bit userland), ARMv7 hard-float
(32-bit Pi 2/3/4 class hardware with ARM divide/NEON support), and x86-64.
All are **Pd32** (normal single-precision Pd, independent of OS bitness).
The 32-bit build does not target original Pi 1/Pi Zero ARMv6 hardware.
Check `getconf LONG_BIT` and `file -L "$(command -v pd)"` on the target.
Unpack only the matching ZIP into a Pd search path; each ZIP has `b4Lib/` at
its root. A ZIP is not a Deken package. Restart Pd if replacing a loaded binary.

Build environment: x86-64 Linux, Clang 17 + LLD. Network access and official Pd
headers were unavailable in the container. `tools/m_pd.h` is a deliberately
minimal Pd32 ABI declaration header checked against the public Pd 0.55-2 API
and used exclusively for sysroot-free builds and mock tests. It is not a full Pd
SDK. All three builds are actual ELF shared objects with exported `rhythm_setup`
and unresolved references only to public Pd functions. No target libc or
compiler runtime library is linked. A normal release should be rebuilt against
and tested with the official Pd SDK. Source reference:
https://github.com/pure-data/pure-data/blob/0.55-2/src/m_pd.h

Reproduce the supplied Linux binaries (Clang 17 / LLD required):

```sh
./tools/build-prebuilts.sh
make test
cc -std=c11 -O2 -Wall -Wextra -Wno-cast-function-type -Itools -rdynamic \
    tests/test_adapter.c -ldl -o tests/test_adapter
./tests/test_adapter "$PWD/build/prebuilt/linux-amd64/b4Lib/rhythm.pd_linux"
```

The core unit tests cover 2,686,700 exhaustive small mappings and large products,
negative positions, duplicate ticks, cycle crossings, queued changes and seeks.
The adapter test loads the actual x86-64 shared object using a mock Pd host and
checks setup, constructor, outlet ordering, rests, signed/fractional values,
rotation, reverse, validation and queue activation. Both passed in the build
container. ARM ELF machine type, ARM hard-float ABI, exported setup and imports
were inspected. No actual Pd process, ARM device, or macOS build was available
for runtime verification. An attempted macOS cross-link failed because the
available LLD did not support the macOS platform; no macOS binary is included.

### Real Pd smoke test

With the installed `b4Lib` directory in `/path/to/externals`, run:

```sh
pd -nogui -batch -path /path/to/externals -open tests/smoke.pd
```

Expect the following console output (additional Pd startup lines are normal):

```
cycle: bang
step: 0
event: 1
step: 1
step: 2
event: 0.6
step: 3
event: 1
step: 4
cycle: bang
step: 0
event: 1
```

Open `rhythm-help.pd` interactively for further experiments.
