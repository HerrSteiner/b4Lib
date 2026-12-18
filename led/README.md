# b4Lib / led

A passive color indicator for Pure Data with one float inlet and no outlets.
It also accepts floats on an optional receive symbol. The inlet stays active.
No DSP, metronome or external GUI library is needed.

## Install

In the Pd32 archive, open your platform folder. Merge its **b4Lib** contents
into the installed b4Lib directory. Keep **led.tcl** and **led-help.pd**
beside the binary. Put the parent directory of b4Lib on Pd's search path.
Use the normal Tcl/Tk GUI in Pd Vanilla. Pd32 refers to Pd's float precision,
including standard Pd on 64-bit computers.

Create `[b4Lib/led]` and connect a number box. Send 0, 0.5 and 1 to see
black, half red (#800000) and full red. Right-click and choose **Help** to
try all six shapes, a reversed range and a local receive symbol.

## Editing

- Right-click the shape and choose **Properties**. Enter colors as #RRGGBB,
  click a swatch or use **Choose...**. The strip previews the gradient from
  A to B in the selected shape.
- In edit mode, select the LED and drag the blue lower-right handle. The
  number by the outline shows the proposed size. Release to commit one
  undoable change. Escape cancels the drag. The upper-left corner stays put.
- Size is the side of the square bounding box. One size keeps the circle
  round and gives every triangle the same width and height. Inlet and
  selection marks disappear in run mode and on a graph-on-parent display.
- Enter a **Receive symbol** such as `$0-led` in Properties, and send floats
  with `[s $0-led]` in the same patch. Several LEDs can share one name.
  Clear the field to unbind it. The word `empty` is reserved for no receive.
- **Apply** updates the patch and keeps the dialog open. **OK** applies and
  closes. **Cancel** discards edits made since the last Apply. Save the patch
  to retain the settings. Undo and redo cover property changes and resizing.
  Changing **Initial value** also sets the current reading immediately.
  Later incoming values never overwrite the initial value in the saved patch.

## Creation arguments

Each argument is optional. Supply them in order up to the last one you need.

| Position | Meaning | Default | Accepted values |
| --- | --- | --- | --- |
| 1 | Initial value | 0 | Finite float |
| 2 | Size in pixels | 20 | Integer from 8 to 2048 |
| 3 | Shape | circle | circle, square, up, down, left, right |
| 4 | Value A | 0 | Finite float |
| 5 | Value B | 1 | Finite float |
| 6 | Color A | #000000 | #RRGGBB |
| 7 | Color B | #ff0000 | #RRGGBB |
| 8 | Receive symbol | empty | Optional Pd symbol |

```
[b4Lib/led 0.5]
[b4Lib/led 100 32 square 100 1999 #152b37 #00af8e]
[b4Lib/led 0 26 right 2 -2 #24549e #ff922b status]
```

Use Properties for names containing dollar arguments, spaces or punctuation.
As with grmeter, the saved patch encodes these as @ followed by hexadecimal
UTF-8 so that local dollar arguments expand anew on load. The dialog shows
plain text and accepts up to 240 UTF-8 bytes on one line.

## Numeric behavior and redraws

The indicator clips to the numeric interval while preserving the orientation
of the endpoints. Each RGB channel is interpolated linearly and rounded to
the nearest 8-bit value. With A = 2 and B = -2, inputs above 2 show A,
0 gives the midpoint, and inputs below -2 show B. With A = 100 and B = 1999,
the midpoint is 1049.5. If A and B coincide the display stays at color A.
No division occurs in that case. NaN inputs are ignored and infinities clip
to the corresponding numeric end. When the range changes, the last input is
evaluated against the new endpoints.

Repeated inputs and unchanged clipped values skip interpolation. A changed
reading with the same RGB result needs no GUI message. Pd queues at most
one pending paint per visible LED and the newest color wins. Only the
shape's fill changes. Hidden instances keep their reading for the next draw.
Very brief pulses can pass between GUI updates. Stretch them upstream if
every trigger must be visible.

## Building and testing

Put the source directory `led/` beside `grmeter/` in b4Lib. The existing
`ci/build.py` discovers its Makefile, stages the Tk file and the help patch,
and runs the native tests. For a standalone build, use pd-lib-builder 0.7.0
and a Pd SDK with both m_pd.h and g_canvas.h. Run these commands in `led/`.

```sh
make PDLIBBUILDER_DIR=/path/to/pd-lib-builder PDINCLUDEDIR=/path/to/pure-data/src
make test
PD=/path/to/pd python3 tests/check.py
PD=/path/to/pd python3 tests/gui.py
```

The last test needs a display and launches a temporary Pd patch with GUI
instrumentation. The installed-namespace test in tests/smoke.pd exits Pd
automatically. Use the normal help patch for interactive testing.

On Linux with GCC, run `python3 tests/stress.py` with PDINCLUDEDIR and PD
set in the environment. This optional headless test delivers 20,000 floats
to 512 receivers, then deletes the entire bank. It checks address errors,
undefined behavior and floating-point division by zero. Leak detection is
disabled because the host is a separate, unsanitized Pd build.

## License

MIT. The receive-name encoding follows the implementation in b4Lib/grmeter.
