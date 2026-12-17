# b4Lib / eq5~

Five freely movable bands, linked stereo or mono, with a vector editor for vanilla Pd.
The audio path uses the host sample rate and adds no block delay or lookahead.
The two line traces show output amplitudes from −90 to 0 dBFS. The foreground
line shows the combined EQ target in dB, on a separate ±24 dB scale.
The display spans 20 Hz to the lower of 20 kHz and 0.49 × sample rate.

## Build and installation

Place this **eq5~** folder beside **rhythm** and **textmorph** in b4Lib.
The current b4Lib workflow discovers the Makefile, builds the binary, runs native
tests and stages the help patch, Tcl script and README with the binary.
Run the existing **Build b4Lib** workflow manually. No workflow edit or
additional package installation is required. The Windows build uses Win32
threads and the Linux and macOS builds use pthreads.

For a local build from this directory, use the Pd source headers (including
g_canvas.h) and pd-lib-builder 0.7.0. Example for Linux or macOS:

```sh
make PDINCLUDEDIR=/path/to/pure-data/src PDLIBBUILDER_DIR=/path/to/pd-lib-builder
make test
PD=/path/to/pd python3 tests/check.py
```

With a MinGW toolchain also set PDBINDIR to the directory containing pd.dll.
Use the b4Lib CI settings for the universal Mac build and cross builds.
Copy the resulting eq5~ binary, **eq5.tcl**, and eq5~-help.pd into the
same b4Lib directory on Pd's search path. The Tcl file is required for the editor.
The DSP and preset API also work in headless Pd. The CI target is Pd 0.56-2
with 32-bit samples. All filter coefficients and states are double precision.

## Patching

- `[b4Lib/eq5~]` and `[b4Lib/eq5~ 1]` have one signal inlet and one signal outlet.
- `[b4Lib/eq5~ 2]` has L/R signal inlets and outlets. Both channels share controls
  and have independent filter state and traces.
- The five remaining inlets address bands 1 through 5 in fixed order.
  Send a float for Hz, a pair for Hz and gain in dB, or a triple for Hz, dB and Q.
  Omitted values are retained. The final outlet emits one list on `dump`.
- Signal inlet 1 also handles the messages below. Ordinary edits and recalls
  produce no control output.

| Message | Effect |
| --- | --- |
| `dump` | Output a 25-atom preset |
| `reset` | Restore the five default bands |
| `band 3 800 -4 1.5` | Set Hz, dB and Q, with trailing values optional |
| `freq 3 800`, `gain 3 -4`, `q 3 1.5` | Set one parameter |
| `enable 3 0` | Disable band 3, retaining its settings. Use 1 to enable |
| `type 1 hp`, `type 1 ls` | 12 dB/oct high-pass or low shelf |
| `type 5 lp`, `type 5 hs` | 12 dB/oct low-pass or high shelf |
| `bypass 1` | Fade to dry. Use 0 to return to the EQ |
| `analyzer 0` | Stop spectrum capture and display. Use 1 to resume |
| `fps 20` | Set the spectrum target rate from 1 to 60 fps |
| `size 560 196` | Set logical pixel size, limited by text measurements |

The three middle bands use `peak`. Q ranges from 0.25 to 30 for bells and
0.25 to 5 for shelves and pass filters. Gain is limited to ±24 dB. Frequencies
are stored within 20–20000 Hz and limited at processing time for lower sample rates.
The shelf gain stays stored in pass mode. The cut handle moves horizontally
at 0 dB. The nominal pass slope is 12 dB/octave. A Q of 0.7071 gives the
Butterworth setting. Boosting several overlapping bands can exceed full scale.
Allow headroom in your patch.

## Presets

Connect the last outlet to `[text set presets 0]` and create
`[text define -k presets]`. Send `dump` to store the current row. Send 0 to
`[text get presets]` and connect its left outlet to the EQ's first inlet to recall.
The help patch demonstrates this using a local text. Each group has five atoms
in the order `enabled type Hz dB Q`. Here is one complete row:

```
1 ls 100 0 0.707107 1 peak 250 0 1 1 peak 1000 0 1 1 peak 4000 0 1 1 hs 10000 0 0.707107
```

Enable values at or above 0.5 turn the band on. The whole row is validated
before any band is changed. Invalid types, lengths and nonfinite numbers
reject the row. The same row works for either channel count. Patch saving
also preserves bypass, analyzer on/off, frame rate, size, font and colours.
These instance settings are independent of preset recall.

## Mouse controls

Drag a dot horizontally for Hz and vertically for gain. Dots can cross.
A filled dot is selected. Click **Band** to cycle through coincident points.
Drag the Hz, dB and Q readouts vertically. Hold Shift at the start for fine
adjustments. Click **Type** to switch either end band. A dashed curve indicates
global bypass and a dashed handle indicates a disabled band.

Click the left column to toggle Spect. or Bypass. Drag the lower-right
triangle to resize. Right-click → Properties offers dimensions, font size
in pixels, frame rate and five colours. Type #RRGGBB or use the colour
chooser. The graph takes the extra space while the left column and bottom
row follow the font. The minimum size is computed by Tk.

## Implementation

Matched biquad responses use minimum-phase spectral factors and a normalized
two-junction lattice. Each junction interpolates between unit-length vectors
over 15 ms. The interpolated junctions are contractive, including interrupted
ramps. No coefficient solving or trigonometry runs per audio sample.
The response plot evaluates the same target coefficients as the DSP.
The shelf fit uses the matched two-pole Butterworth design at the default Q
and a damping approximation for adjustable Q. As with other minimum-phase EQs,
the phase response depends on the settings.

The analyzer uses an in-tree radix-2 FFT with a 4096-sample Hann window.
A Pd clock exchanges the newest audio window with a sleeping worker using a
nonblocking lock. Pd alone owns the audio ring. The worker never calls Pd or
Tk. While disabled or hidden, capture and the clock stop and the worker
sleeps after any outstanding calculation. The grid is retained between edits.
The FFT is display-only and contributes no audio delay.

MIT, under the b4Lib license.
