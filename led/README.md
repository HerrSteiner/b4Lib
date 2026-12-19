# b4Lib / led

A passive color indicator for Pure Data with one float inlet and no outlets.
It also accepts floats on an optional receive symbol. The inlet stays active.
No DSP, metronome or external GUI library is needed.

## Install

In the Pd32 archive, open your platform folder. Quit Pd and merge the files
inside **b4Lib** into your installed b4Lib directory. Replace the binary and
**led.tcl** together, and keep the new **led-help.pd** beside them. Restart
Pd with the parent directory of b4Lib on the search path.
Use the normal Tcl/Tk GUI in Pd Vanilla. Pd32 refers to Pd's float precision,
including standard Pd on 64-bit computers.

Create `[b4Lib/led]` and connect a number box. Send 0, 0.5 and 1 to see
black, half red (#800000) and full red. Right-click and choose **Help** to
try all six shapes with labels and outlines, a reversed range and a local
receive symbol. Existing patches open with their original appearance.

## Label and outline

Right-click the LED and choose **Properties**. The gradient shows the outline
across the range. A separate sample shows the label beside the midpoint color.
The previews are compact. Use **Apply** to check the actual size and placement
in the patch.

- **Label** starts blank. Enter text to show it, or clear the field to remove
  the text item entirely. Choose the font, size in pixels and text color.
  The default font follows Pd. X and Y offsets place the left center of the
  text relative to the LED's top-left corner. Positive X moves right, positive
  Y moves down. For example, on a 20 px LED, X = 26 and Y = 10 put the label
  to its right. The default offsets of 0 and -10 place it above the LED.
  The label follows the LED when moved. Select the shape to move it.
- **Outline** starts black with a width of 0, which disables it. Set the
  width to 1 or 2 pixels for a thin border in the chosen color. The stroke
  follows the shape inside its original footprint. Its displayed width is
  limited to one third of the side, rounded down, to leave a visible fill.
  The requested width stays saved when you shrink the LED and takes effect
  again when there is room.

Only the fill responds to values. The outline uses Tk's built-in shape stroke,
so no separate frame item is created. The float handler sends no label or
outline commands. Labels and strokes follow Pd zoom, also on graph-on-parent
displays. Leave room for the label in the parent view.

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
The first eight arguments keep their original meanings. Saving omits trailing
style defaults. Patches using the added fields require the updated external.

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
| 9 | Outline width | 0 | Integer from 0 to 2048 px |
| 10 | Outline color | #000000 | #RRGGBB |
| 11 | Label | empty | Optional text |
| 12 | Label X offset | 0 | Integer from -4096 to 4096 px |
| 13 | Label Y offset | -10 | Integer from -4096 to 4096 px |
| 14 | Label font | Pd | Pd or a font family |
| 15 | Label size | 12 | Integer from 6 to 72 px |
| 16 | Label color | #000000 | #RRGGBB |

```
[b4Lib/led 0.5]
[b4Lib/led 100 32 square 100 1999 #152b37 #00af8e]
[b4Lib/led 0 26 right 2 -2 #24549e #ff922b status]
[b4Lib/led 0 20 circle 0 1 #ffffff #ff4400 empty 2 #182d41 Gate 26 10]
```

Use Properties for labels and names containing dollar arguments, spaces or punctuation.
As with grmeter, the saved patch encodes these as @ followed by hexadecimal
UTF-8 so that local dollar arguments expand anew on load. The dialog shows
plain text and accepts up to 240 UTF-8 bytes on one line. For instance, a
label of `$0-Gate` shows the local Pd instance number followed by `-Gate`.
To show the literal word `empty` as a label, enter it in Properties.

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
