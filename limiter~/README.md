# b4Lib / limiter~

A sample-peak limiter for Pd with zero samples of added delay. It works at the
patch sample rate and uses no lookahead, oversampling or true-peak estimation.
Each instance has its own detector state. Right-click the object and choose
**Help** for a stereo example with meters and a stored preset.

## Creation arguments

```
[b4Lib/limiter~ channels ceiling threshold attack release softknee link]
```

Use `1` for mono or `2` for stereo. With no arguments the object starts in
mono. You can stop after any argument and the remaining controls use the
defaults in the table below. Supply the channel count whenever you include
control values. Each value uses the same range as its inlet.

- `[b4Lib/limiter~ 2 -1 -6]` sets the stereo ceiling to −1 dBFS and threshold to −6 dBFS.
- `[b4Lib/limiter~ 2 -1 -6 2 120 4 1]` also sets a 2 ms attack, 120 ms release,
  4 dB knee and linked stereo detection.

To turn a preset into startup settings, paste the six numbers from `dump`
after the channel count. Live edits affect the current instance. Reopening
the patch uses the values written in the object box.

## Connections

| Object | Inlets from left to right | Outlets from left to right |
| --- | --- | --- |
| `[b4Lib/limiter~]` or `[b4Lib/limiter~ 1]` | Audio, then six floats | Audio, reduction in dB, preset list |
| `[b4Lib/limiter~ 2]` | Audio L, audio R, then six floats | Audio L, audio R, reduction L, reduction R, preset list |

Use the six float inlets in the order below. You can also send a selector
and value such as `threshold -6` or `link 0` to the leftmost inlet.

| Control | Range | Default | Effect |
| --- | --- | --- | --- |
| `ceiling` | −60 to 0 dBFS | −1 | Maximum absolute output sample level |
| `threshold` | −60 to 0 dBFS | −1 | Input level mapped to the ceiling with a hard knee |
| `attack` | 0 to 100 ms | 0 | Build-up time of sustained gain reduction |
| `release` | 1 to 5000 ms | 100 | Recovery time constant of the sustained envelope |
| `softknee` | 0 to 24 dB | 0 | Width of the transition centred on threshold. Zero gives a hard knee |
| `link` | 0 or 1 | 1 | Stereo detector mode. Mono retains this value for preset exchange |

With equal ceiling and threshold, quiet signals pass at unity gain. The gain
below the knee is **ceiling minus threshold** in dB. For example, a ceiling
of −1 and threshold of −6 raises quiet signals by 5 dB. To limit peaks
without raising the level, move both values together. The knee bends the
curve gradually over the selected width. At the threshold the reduction
is one eighth of the knee width in dB.

For stereo mixes use `link 1`. The higher absolute sample drives both channels
so the stereo image stays in place. Use `link 0` for two independent detectors
with the same control settings.

## Presets and meters

Send `dump` to inlet 1. Connect the rightmost outlet to `[text set presets 0]`
and create `[text define -k presets]`. To recall row 0, send `0` to
`[text get presets]` and connect its left outlet to inlet 1. Save the parent
patch to persist the text. A row contains six numbers in this order.

```
ceiling  threshold  attack  release  softknee  link
-1       -6         2       120      4         1
```

Send only the numbers. Both channel counts accept the same row. The entire
row is validated before any control changes. Invalid values raise a Pd error
and keep the previous settings. Only an explicit `dump` emits a preset.

Connect each reduction outlet directly to the **left inlet of a Pd [vu]**.
The meter reads 0 dB at rest and −6 dB for 6 dB of attenuation. It shows
the deepest gain reduction in each roughly 33 ms window, down to −100 dB.
This excludes the static gain from the ceiling and threshold controls.

## Timing and sound

Even with a long attack, the limiter must reduce an over-limit sample as soon
as it arrives. A fast envelope catches it and recovers with a 1 ms time
constant. A second envelope follows that demand with the selected attack and
release. The stronger reduction wins on every sample. At 0 ms attack, the
full reduction follows the selected release immediately. Longer attacks let
short peaks recover sooner and can add audible distortion on hot material.
The time constants act on the excess linear amplitude ratio above unity.

Threshold drive, knee width and rising ceiling changes ramp over 5 ms while
DSP runs. A lower ceiling applies on the next sample. Parameter smoothing
never delays the audio. Peaks between samples can exceed the sample ceiling.

## Build

Put the `limiter~/` directory beside `eq5~/`, `rhythm/` and `textmorph/`.
The b4Lib build script discovers its Makefile and stages the external in
the b4Lib namespace. This C external uses Pd's public header and the C math
library. The build uses pd-lib-builder 0.7.0.

For a local build from this directory, set the paths to your Pd headers,
pd-lib-builder and Pd executable. On Debian with the corresponding development
packages installed, run the following commands.

```sh
make PDINCLUDEDIR=/usr/include/pd PDLIBBUILDER_DIR=/usr/share/pd-lib-builder
make test
PD=pd python3 tests/check.py
```

On macOS use the matching Pd SDK's `src` directory and the directory containing
`Makefile.pdlibbuilder`. On Windows with MinGW set `PDBINDIR` to the directory
containing `pd.dll`. The b4Lib workflow supplies these paths for its targets.

For manual installation, place the compiled `limiter~` file for your platform
and `limiter~-help.pd` together in the `b4Lib/` folder under a Pd search path.
Use the qualified name `[b4Lib/limiter~]` to distinguish it from zexy's
`[limiter~]`, which has a different signal interface.

MIT license. See LICENSE.
