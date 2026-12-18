# SPDX-License-Identifier: MIT
# Run with wish tests/widget.tcl in a graphical session.
wm withdraw .
source [file join [file dirname [info script]] .. grmeter.tcl]
proc pdsend {args} {set ::message [lindex $args 0]}
proc check {condition} {
    if {![uplevel 1 [list expr $condition]]} {error "failed: $condition"}
}
proc test {} {
    ::b4gr::calibrate 40 {0 0 -3 6 -6 12 -12 18 -18 24 -24 28 -36 32 -60 36 -100 40}
    canvas .c
    set opts {18 120 1 empty GR-L 0 -10 Pd 12 #404040 #181818 #c53434}
    ::b4gr::draw .c id 0 0 1 0 0 $opts
    set items [.c find all]
    check {[.c coords id.mask] eq [.c coords id.fill]}
    check {[.c itemcget id.fill -fill] eq "#c53434"}
    check {[llength [.c find withtag id.tick]] >= 5}
    ::b4gr::level .c id 12
    check {[.c coords id.mask] eq {2.0 37.0 16.0 118.0}}
    ::b4gr::level .c id 40
    check {[.c coords id.mask] eq {2.0 118.0 16.0 118.0}}
    check {[.c find all] eq $items}
    ::b4gr::move .c id 42 17
    check {[.c coords id.frame] eq {42.0 17.0 60.0 137.0}}
    ::b4gr::draw .c id 40 20 2 0 0 [lreplace $opts 2 2 0]
    check {[llength [.c find withtag id.tick]] == 0}
    check {[.c coords id.frame] eq {40.0 20.0 76.0 260.0}}
    ::b4gr::erase .c id
    check {[llength [.c find all]] == 0}

    ::b4gr::properties .meter $opts
    ::b4gr::properties .meter $opts
    set label {GR-L / Å [-6]}
    set ::b4gr::opt(.meter,label) $label
    set ::b4gr::opt(.meter,receive) {$0-gr}
    ::b4gr::setcolor .meter #20567a
    .meter.buttons.apply invoke
    check {[::b4gr::decode [lindex $::message 6]] eq $label}
    check {[::b4gr::decode [lindex $::message 5]] eq {$0-gr}}
    check {[lindex $::message end] eq "#20567a"}
    .meter.buttons.ok invoke
    check {![winfo exists .meter]}
    check {[array size ::b4gr::opt] == 0}
    puts "grmeter Tk drawing and dialog passed"
}
if {[catch test result]} {
    puts stderr $::errorInfo
    exit 1
}
exit 0
