# b4Lib / grmeter

A vertical gain-reduction indicator for Pure Data. One control inlet accepts
signed dB floats. The object has no outlets, audio processing or clock.
Connect a gain-reduction outlet of `[b4Lib/compressor~]` or
`[b4Lib/limiter~]` directly. Use one meter for each stereo channel.

## Install

Choose your platform in the Pd32 archive. Merge the files in its `b4Lib`
directory into your installed `b4Lib` directory, keeping **grmeter.tcl**
next to the binary. Pd's search path should include the parent of `b4Lib`.
These builds target Pd 0.56-2 with 32-bit samples on both 32- and 64-bit CPUs.
The widget uses the standard Pd Tcl/Tk GUI. Right-click and select **Help**
to run the interactive example without turning on DSP.

## Examples

```
[b4Lib/grmeter]
[b4Lib/grmeter 18 120 0 empty GR-L 9 -12]
[b4Lib/grmeter 18 120 1 empty GR-R 9 -12]
```

The pair shares one visible scale on the right. For a received value of 0 dB
the display is empty. At −6 dB the first 12 bars are lit. Positive values
display as 0 and values below −100 dB fill the meter. No conversion by
`[dbtorms]` or subtraction of 100 is needed. Sending 0 clears the last reading.
The producer sets the update rate. There is no additional decay or peak hold.

## Properties

Right-click the body of the meter and choose **Properties**. Select
**Background**, **Label** or **Bars**, then click a palette swatch or
**Compose color**. Label also sets the color of the scale. The sample
in the dialog illustrates the colors at −12 dB. **Apply** changes the meter
and leaves the dialog open. **OK** applies and closes. **Cancel** discards
changes since the last Apply. Pd Undo and Redo work on each applied change.
Save the patch to retain settings. The live dB reading is transient.

All creation arguments are optional and positional. Supply a prefix of this list.

| Argument | Default | Meaning |
| --- | --- | --- |
| width | 18 | 8–512 pixels at normal zoom |
| height | 120 | 84–2048 pixels |
| scale | 1 | 1 displays ticks and numbers, 0 hides both |
| receive | empty | Optional receive name. The inlet remains available |
| label | empty | Optional text |
| x offset | 0 | Label anchor relative to the upper left |
| y offset | −10 | Relative to the upper left, negative moves up |
| font | Pd | Pd's font family or a family from the dialog |
| size | 12 | Label size in pixels, 6–72 |
| background | #404040 | Unlit area and gaps |
| label color | #181818 | Text and scale |
| bars | #c53434 | All lit segments |

Offsets accept integers from −4096 to 4096. Use **Properties** to enter
multiword labels or a local receive name such as `$0-gr`. Text fields allow
240 UTF-8 bytes on a single line. The symbol `empty` means no text. Unusual
names are stored as @ followed by hexadecimal UTF-8 to preserve spaces, dollar
signs and punctuation across Pd file saves. The dialog displays ordinary text.

## Calibration and refresh

The 40 segments use linear interpolation between these marks. A small negative
reading always lights the first bar. Short widgets omit crowded scale numbers.

| Gain change (dB) | 0 | −3 | −6 | −12 | −18 | −24 | −36 | −60 | −100 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Lit bars | 0 | 6 | 12 | 18 | 24 | 28 | 32 | 36 | 40 |

Repeated values return immediately. Changes within one segment generate no
GUI traffic. Pd coalesces queued changes, and Tk moves the edge of a single
rectangle. The scale, bars, label and border stay in place. A hidden meter
retains its last reading and draws it when visible again.

## Build and tests

Place the `grmeter` directory next to the other b4Lib modules. The b4Lib build
script discovers its Makefile. For a standalone build, point pd-lib-builder
at a Pd SDK containing both `m_pd.h` and `g_canvas.h`.

```sh
make PDLIBBUILDER_DIR=/path/to/pd-lib-builder PDINCLUDEDIR=/path/to/pd/src
make test
PD=/path/to/pd python3 tests/check.py
```

With a graphical display, run `wish tests/widget.tcl` to check the Tk drawing,
properties and callbacks. The b4Lib installed-package test loads
`tests/smoke.pd` with the library parent on Pd's search path.
With both dynamics externals installed, open `tests/dynamics.pd` and turn on
DSP. Its constant signals should produce −6 and −12 dB readings. There is
no audio output to the sound card.

## License

MIT. This is an independent implementation for b4Lib. The C and Tcl/Tk
sources contain no copied Pd VU meter or IEM dialog implementation.
