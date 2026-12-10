# textmorph

A control-rate Pure Data external for interpolating between messages in a named
`[text define]`. Instantiate `[textmorph $0-score]` beside
`[text define $0-score]`. Send a float to the left inlet. The outlet sends
one list ready for `[unpack]`. Right-click the object and choose Help for
a working patch.

| Inlet, left to right | Input | Effect |
|---|---|---|
| 1 | float | Look up a zero-based fractional row and emit the result immediately. |
| 2 | float | First column. Any negative value selects the whole row (default). |
| 3 | float | Column count for a slice (default 1). |
| 4 | symbol | Select the named text for subsequent lookups. |

The optional creation arguments are `name first-column column-count`, in that
order. You can also create `[textmorph]` and send `symbol mytext` to inlet 4.
Inlets 2–4 store their settings silently. For abstraction-local names, a
`[symbol $0-score]` object produces the expanded name.

## Reading rows

At 2.7 the lower row is row 2 and the fraction is 0.7. For each column present
in both rows with float atoms, the result is 30% of the lower value plus 70%
of the upper value. All other columns retain their lower-row atom and type.
The output width follows the lower row. For example, morphing from
`0 bass 100 8` toward `10 hat snare` at 0.7 gives `7 bass 100 8`.
At the next integer it gives `10 hat snare`.

* Negative indices return row 0. Indices above the last row return the last
  row. In a one-row text every index selects that row. Integer positions copy
  the selected atoms exactly. NaN indices report an error.
* An empty text or selected empty row emits an empty list (displayed as
  `bang` by Pd). A missing named text reports an error and emits nothing.
* As in Pd's text family, commas and semicolons separate messages.
* A nonnegative first column selects a slice. Nonnegative fractional field
  settings truncate toward zero. A valid zero count emits an empty list.
  A slice that exceeds the selected row reports an error and emits nothing.
  Negative counts in slice mode also report an error. Empty texts always
  emit an empty list. Field settings apply after clamping the row index.
* The text is resolved for every lookup, so edits, clears and replacements
  are immediately visible. Lookup scans from the beginning to the selected
  row. Output is copied before dispatch so downstream edits are safe.
  Up to 32 selected fields fit in a stack buffer. Wider output uses Pd's
  allocator. This object is intended for message-rate sequencing.

## Use the supplied binaries

The prebuilt folder contains a universal macOS external (arm64 and x86_64),
a Windows x86_64 DLL, a Linux x86_64 external and a copy of the help patch.
Open the help patch there to try it. For other patches, add that folder to
Pd’s search path, or copy the matching binary and help patch beside your patch.
All supplied binaries target standard 32-bit-float Pd. The Linux binary and
help patch were exercised with Pd 0.55.2. The macOS and Windows binaries were
cross-compiled; native runtime testing is pending.

## Build and install

Use GNU Make and the bundled pd-lib-builder 0.7.0. Build for the same
architecture and float precision as your Pd application. The following
examples target standard (32-bit float) Pd.

| Platform | Build from this directory |
|---|---|
| Debian / Linux | Install GNU Make, a C compiler and the Pd development headers (Debian packages `build-essential puredata-dev`), then run `make`. |
| macOS | Install the Xcode Command Line Tools. Run `make PDINCLUDEDIR="/Applications/Pd.app/Contents/Resources/src"`, substituting your actual app name. For Apple Silicon you can add `arch=arm64 cflags=-mmacosx-version-min=11.0`. |
| Windows x64 | In an MSYS2 MinGW64 shell with GCC and GNU Make installed, run `make PDINCLUDEDIR="C:/Program Files/Pd/src" PDBINDIR="C:/Program Files/Pd/bin"`. Adjust the paths to the installed Pd distribution. |

Build output is a Pd external for the host system. Place the compiled external
and `textmorph-help.pd` together in a directory on Pd's search path, or run
`make install objectsdir="/path/to/your/Pd/externals"`. Open the help patch.
To run the regression checks, run `python3 tests/check.py` after building.
Set environment variable `PD` to the Pd executable if it is outside PATH.

The implementation uses only m_pd.h, including text_getbufbyname,
binbuf_getnatom and binbuf_getvec. It follows the row separator and field
conventions of Pd's src/x_text.c. The Pd externals HOWTO describes the class,
inlet, outlet and setup conventions used here.

* https://github.com/pure-data/pure-data/blob/master/src/x_text.c
* https://github.com/pure-data/externals-howto
* https://github.com/pure-data/pd-lib-builder

Copyright 2026 Malte Steiner.

Author: Malte Steiner

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

See [https://github.com/HerrSteiner/b4Lib?tab=MIT-1-ov-file](https://github.com/HerrSteiner/b4Lib?tab=MIT-1-ov-file) for more information.
