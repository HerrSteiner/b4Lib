# b4Lib / compressor~

A feed-forward peak or RMS compressor for Pure Data with a mono sidechain,
stereo linking and parallel compression. Processing uses the patch sample rate
and adds **zero samples of audio delay**. The object has no GUI. Right-click
and open **Help** to try the meters, detector switches and preset storage.

## Installation

For the compiled Pd32 package, choose the directory matching your platform.
Copy its `b4Lib` contents into your existing `b4Lib` folder, or put that folder
under a Pd search path. The parent of `b4Lib` must be on Pd's search path for
the qualified object name to resolve. The binaries target Pd 0.56-2 with
32-bit samples, including on 64-bit computers.

## Creation and wiring

```
[b4Lib/compressor~ channels threshold ratio knee attack release makeup detection schpf sidechain link mix]
```

Omit any trailing arguments to use their defaults. With no arguments the
object starts in mono. Give the channel count first whenever you provide
initial settings.

| Object | Signal inlets | Float inlets | Outlets in order |
| --- | --- | --- | --- |
| `[b4Lib/compressor~]` or `[b4Lib/compressor~ 1]` | 1 program, 2 key | 3–13 | Audio, GR, preset |
| `[b4Lib/compressor~ 2]` | 1 left, 2 right, 3 key | 4–14 | Left, right, GR left, GR right, preset |

The key is an optional mono audio input. The first signal inlet also takes
messages such as `ratio 2.5`, `detection 1`, `mix 60`, a complete preset
list or `dump`. The eleven parameter inlets accept control-rate floats.

| Order | Selector | Range | Default | Meaning |
| --- | --- | --- | --- | --- |
| 1 | `threshold` | −80…0 dBFS | −18 | Centre of the compression knee |
| 2 | `ratio` | 1…20 | 4 | Input dB per output dB above the knee |
| 3 | `knee` | 0…36 dB | 6 | Full width of the soft transition. Zero selects hard knee |
| 4 | `attack` | 0.1…200 ms | 10 | Time constant for increasing reduction |
| 5 | `release` | 1…5000 ms | 100 | Time constant for returning toward unity |
| 6 | `makeup` | −24…24 dB | 0 | Gain applied to the wet path |
| 7 | `detection` | 0 or 1 | 0 | 0 peak, 1 RMS |
| 8 | `schpf` | 0…500 Hz | 0 | High-pass cutoff in the detector. Zero bypasses the filter |
| 9 | `sidechain` | 0 or 1 | 0 | 1 selects the external key when connected |
| 10 | `link` | 0 or 1 | 1 | 1 shares stereo gain reduction, 0 runs independent detectors |
| 11 | `mix` | 0…100 % | 100 | 0 dry, 100 fully wet |

## Starting points

| Use | Object box |
| --- | --- |
| Stereo bus with RMS detection and an 80 Hz detector filter | `[b4Lib/compressor~ 2 -12 2 6 30 200 2 1 80]` |
| Parallel drum compression with peak detection | `[b4Lib/compressor~ 2 -30 10 3 5 80 12 0 60 0 1 35]` |
| Stereo ducking from a kick patched to inlet 3 | `[b4Lib/compressor~ 2 -24 8 3 1 150 0 0 0 1 1 100]` |
| Mono RMS compression | `[b4Lib/compressor~ 1 -18 3 6 10 120 0 1]` |

## Detection and sidechain

Peak mode responds to the absolute level of each sample. RMS uses an
exponential running mean of squared samples with a 10 ms time constant.
The RMS detector uses the actual mean power, so a full-scale sine measures
approximately −3.01 dBFS RMS. Short bursts generally trigger less reduction
in RMS mode. Both detectors stay active to allow a 10 ms crossfade between
their gain-reduction envelopes when switching.

With internal detection, the filter acts on a copy of the main input.
At 80–120 Hz it reduces the influence of a kick drum or bass. With an active
external key the same filter acts on the key. Its 12 dB/octave Butterworth
response affects only the detector. For low-frequency ducking triggers, try
`schpf 0` first.

If `sidechain 1` is set and the key inlet is unpatched, the main signal drives
compression. A connected key that falls silent allows the compressor to release.
The connection check is local to the object's inlet. An abstraction's
`[inlet~]` wired to the key counts as a connection even when its own input
is silent.

In linked stereo, the stronger detector demand controls both channels.
Unlinked stereo has independent left and right envelopes. The single external
key produces common gain reduction in either mode. Mono retains the link
setting in presets for exchange with stereo instances.

## Presets and meters

Connect the rightmost outlet to `[text set presets 0]` and create
`[text define -k presets]`. Send `dump` to inlet 1. Send `0` to
`[text get presets]` and connect its left outlet back to inlet 1 to recall.
Save the parent patch to persist the text. A default row is

```
-18 4 6 10 100 0 0 0 0 1 100
```

A row contains exactly eleven numbers in the table order. To use it at
creation, paste it after the channel count. A dump reports the requested
settings even while the DSP is smoothing changes. Only `dump` emits a row.
Invalid values or an incomplete recall leave the existing settings intact.

Connect each GR outlet to the left inlet of a Pd `[vu]`. The reading is
0 dB at rest and negative during attenuation. The meter reports the deepest
reduction in each roughly 33 ms interval, down to −100 dB, before makeup or
mix. You can monitor compression even when listening fully dry.

## Audio implementation

The gain computer works in dB with a quadratic knee. Attack and release
smooth attenuation using exponential time constants. For a sustained step,
one time constant covers about 63% of the change. Transients can pass during
attack, and makeup gain can raise the output above full scale.

Continuous parameter edits use 5 ms ramps. Detector mode, filter changes,
key selection and stereo linking use 10 ms transitions. Interrupted ramps
resume from the current value. The audio path applies a single gain to each
original sample, interpolating linearly between unity and the wet gain.
Dry and wet stay aligned without oversampling, lookahead or delay buffers.

## Building from source

Place the `compressor–/` directory alongside `limiter/` in the b4Lib repository.
The b4Lib build script discovers the Makefile and stages the external,
help patch and documentation. The implementation uses Pd's public API,
double-precision DSP and the C math library. It has no additional dependencies.

To build locally, use Pd 0.56-2 headers and pd-lib-builder 0.7.0. From
the `compressor/` directory, substitute your local paths below.

```sh
make PDINCLUDEDIR=/path/to/pure-data/src PDLIBBUILDER_DIR=/path/to/pd-lib-builder
make test
PD=/path/to/pd python3 tests/check.py
```

For MinGW, set `PDBINDIR` to the directory containing `pd.dll`.
The b4Lib workflow provides the SDK paths and platform flags.

MIT license. See LICENSE.
