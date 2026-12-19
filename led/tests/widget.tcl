# Loaded by tests/gui.py into a temporary copy of led.tcl.
namespace eval ::ledtest {variable paints 0}
proc ::ledtest::waitGUI {{ms 75}} {
    after $ms {set ::ledtest::ready 1}
    vwait ::ledtest::ready
}
proc ::ledtest::check {condition} {
    if {![uplevel 1 [list expr $condition]]} {error "failed: $condition"}
}
proc ::ledtest::painted {args} {incr ::ledtest::paints}
proc ::ledtest::test {} {
    variable paints
    upvar #0 ::b4led::ui ui ::b4led::opt opt
    foreach key [array names ui *,x] {
        set id [lindex [split $key ,] 0]
        set byX($ui($key)) $id
    }
    check {[array size byX] == 4}
    set id $byX(50)
    set c $ui($id,c)
    set top [winfo toplevel $c]
    if {[::b4led::editing $top]} {pdsend "$top editmode 0"; waitGUI}
    check {[$c itemcget $id.body -fill] eq "#800000"}
    check {[$c itemcget $id.body -outline] eq "" && ![llength [$c find withtag $id.label]]}
    check {[$c itemcget $byX(160).body -fill] eq "#808080"}
    check {[$c itemcget $byX(240).body -fill] eq "#800080"}
    check {[$c itemcget $byX(310).body -fill] eq "#342211"}
    check {[$c itemcget b4led_edit -state] eq "hidden"}
    set items [$c find withtag $id]
    trace add execution ::b4led::color enter ::ledtest::painted
    pdsend "b4-in 0.5"
    pdsend "b4-in 0.50001"
    waitGUI
    check {$paints == 0}
    pdsend "b4-in 1"
    waitGUI
    check {$paints == 1 && [$c itemcget $id.body -fill] eq "#ff0000"}
    foreach v {1 10 2 300 10 1} {pdsend "b4-in $v"}
    waitGUI
    check {$paints == 1 && [$c find withtag $id] eq $items}
    # An even-length alternating burst returns to the painted color. A
    # second burst ends on black and must generate exactly one update.
    pdsend "b4-burst 100000"
    waitGUI 150
    check {$paints == 1}
    pdsend "b4-burst 100001"
    waitGUI 150
    check {$paints == 2 && [$c itemcget $id.body -fill] eq "#000000"}
    pdsend "b4-shared -10"
    waitGUI
    check {[$c itemcget $byX(160).body -fill] eq "#ff00ff"}
    check {[$c itemcget $byX(240).body -fill] eq "#ff0000"}
    check {[$c itemcget $byX(310).body -fill] eq "#342211"}
    pdsend "b4-shared 2000"
    waitGUI
    check {[$c itemcget $byX(160).body -fill] eq "#00ff00"}
    check {[$c itemcget $byX(240).body -fill] eq "#0000ff"}
    check {[$c itemcget $byX(310).body -fill] eq "#342211"}
    trace remove execution ::b4led::color enter ::ledtest::painted

    # Go through the same Pd callback as the Properties context menu.
    pdsend "$top done-popup 0 56 106"
    waitGUI
    set w .$id
    check {[winfo exists $w]}
    check {$opt($w,initial) == 0.5 && $opt($w,size) == 20}
    check {$opt($w,label) eq "" && $opt($w,stroke) == 0 && $opt($w,outline) eq "#000000"}
    foreach f [list $w.outline.stroke $w.outline.outline $w.outline.pickoutline \
                    $w.label.text $w.label.dx $w.label.dy $w.label.family $w.label.fontsize \
                    $w.label.color.ink $w.label.color.pickink] {
        check {[winfo ismapped $f]}
        set other [winfo containing [expr {[winfo rootx $f]+[winfo width $f]/2}] \
                                   [expr {[winfo rooty $f]+[winfo height $f]/2}]]
        check {$other eq $f || [string first "$f." $other] == 0}
    }
    # First test each feature independently, including literal text.
    set opt($w,label) {empty}
    $w.buttons.apply invoke
    waitGUI
    check {[$c itemcget $id.label -text] eq "empty" && [$c itemcget $id.body -outline] eq ""}
    set opt($w,label) {}
    set opt($w,stroke) 2
    $w.buttons.apply invoke
    waitGUI
    check {![llength [$c find withtag $id.label]] && [$c itemcget $id.body -outline] eq "#000000"}
    check {[$c itemcget $id.body -width] == 2 && [$c find withtag $id] ne {}}
    check {[llength [$c find withtag $id]] == [llength $items]}
    set opt($w,stroke) 0
    set opt($w,outline) #102030
    set opt($w,label) {$0-gate}
    $w.buttons.apply invoke
    waitGUI
    check {[regexp {^[0-9]+-gate$} [$c itemcget $id.label -text]]}
    check {[$c itemcget $id.body -outline] eq ""}
    check {$opt($w,label) eq {$0-gate}}
    set text {Grøn Å [clock], {B}; 50%}
    set opt($w,label) $text
    set opt($w,dx) -4
    set opt($w,dy) -12
    set opt($w,family) {DejaVu Sans}
    set opt($w,fontsize) 14
    set opt($w,ink) #224466
    set opt($w,stroke) 2
    set opt($w,receive) {$0-led}
    set opt($w,ca) #00ff00
    set opt($w,cb) #0000ff
    set opt($w,a) 2
    set opt($w,b) 2
    ::b4led::preview $w
    check {[llength [$w.range.ramp find withtag sample]] == 1}
    check {[$w.label.sample itemcget sampleLabel -text] eq $text}
    check {[$w.range.ramp itemcget sample -outline] eq "#102030"}
    $w.buttons.apply invoke
    waitGUI
    check {[$c itemcget $id.body -fill] eq "#00ff00"}
    set opt($w,b) -2
    foreach i {0 1 2 3 4 5} expected {oval rectangle polygon polygon polygon polygon} {
        $w.main.shape current $i
        $w.buttons.apply invoke
        waitGUI
        check {[$c type $id.body] eq $expected}
        check {[$c itemcget $id.body -width] == 2 && [$c itemcget $id.body -outline] eq "#102030"}
        check {[$c itemcget $id.label -text] eq $text && [$c itemcget $id.label -fill] eq "#224466"}
        check {[$c coords $id.label] eq {46.0 88.0}}
        check {[lindex [$c itemcget $id.label -font] 1] == -14}
        set before [$c find withtag $id]
        foreach v {2 0 -2} color {#00ff00 #008080 #0000ff} {
            pdsend "b4-in $v"
            waitGUI
            check {[$c itemcget $id.body -fill] eq $color && [$c find withtag $id] eq $before}
            check {[$c itemcget $id.body -outline] eq "#102030" && [$c itemcget $id.body -width] == 2}
            check {[$c itemcget $id.label -text] eq $text && [$c itemcget $id.label -fill] eq "#224466"}
        }
    }
    check {$opt($w,receive) eq {$0-led}}
    check {$opt($w,label) eq $text && $opt($w,family) eq "DejaVu Sans"}
    set opt($w,label) {}
    set opt($w,stroke) 0
    $w.buttons.apply invoke
    waitGUI
    check {![llength [$c find withtag $id.label]] && [$c itemcget $id.body -outline] eq ""}
    pdsend "$top undo"
    waitGUI
    check {$opt($w,label) eq $text && [$c itemcget $id.body -width] == 2}
    check {[$c itemcget $id.label -text] eq $text}
    pdsend "b4-in 2"
    waitGUI
    pdsend "b4-local -2"
    waitGUI
    check {[$c itemcget $id.body -fill] eq "#0000ff"}
    pdsend "b4-in 0"
    waitGUI
    check {[$c itemcget $id.body -fill] eq "#008080"}
    $w.buttons.ok invoke
    waitGUI
    check {![winfo exists $w]}
    pdsend "$top editmode 1"
    waitGUI
    check {[$c itemcget b4led_edit -state] eq "normal"}
    pdsend "$top mouse 55 105 1 0"
    pdsend "$top mouseup 55 105 1 0"
    waitGUI
    check {[llength [$c find withtag b4led_grip]] == 1}
    foreach z {1 2} {
        if {$z == 2} {
            if {[llength [info commands ::pd_canvaszoom::setzoom]]} {
                ::pd_canvaszoom::setzoom $c 120
                $c xview moveto 0
                $c yview moveto 0
            } else {
                pdsend "$top zoom 2"
            }
            waitGUI 150
        }
        set n $ui($id,size)
        lassign [$c coords b4led_grip] l t r b
        set x [expr {round(($r+$l)*0.5)}]
        set y [expr {round(($b+$t)*0.5)}]
        event generate $c <Motion> -x $x -y $y
        event generate $c <ButtonPress-1> -x $x -y $y
        check {[info exists ::b4led::drag($c)]}
        incr x [expr {12*$z}]
        incr y [expr {9*$z}]
        event generate $c <B1-Motion> -x $x -y $y
        check {[llength [$c find withtag b4led_preview]] == 2}
        event generate $c <ButtonRelease-1> -x $x -y $y
        waitGUI
        check {$ui($id,size) == $n+12 && $ui($id,x) == 50*$ui($id,z)}
        check {[$c itemcget $id.body -width] == 2*$z}
        lassign [$c coords $id.label] lx ly
        check {$lx == 46*$z && $ly == 88*$z}
        check {[$c itemcget $id.label -text] eq $text}
        check {abs([lindex [$c itemcget $id.label -font] 1]) >= 12*$z}
        check {![llength [$c find withtag b4led_preview]]}
    }
    pdsend "$top undo"
    waitGUI
    check {$ui($id,size) == 32}
    pdsend "$top redo"
    waitGUI
    check {$ui($id,size) == 44}
    pdsend "$top editmode 0"
    waitGUI
    check {[$c itemcget b4led_edit -state] eq "hidden"}
    pdsend "$top savetofile saved.pd ."
    waitGUI
    set f [open saved.pd]
    set saved [read $f]
    close $f
    regsub -all {\s+} $saved " " saved
    check {[string first {b4Lib/led 0.5 44 right 2 -2 #00ff00 #0000ff @24302d6c6564} $saved] >= 0}
    check {[string first "2 #102030 [::b4led::encode $text] -4 -12 [::b4led::encode {DejaVu Sans}] 14 #224466" $saved] >= 0}
    pdsend "$top done-popup 0 [expr {55*$ui($id,z)}] [expr {105*$ui($id,z)}]"
    waitGUI
    check {[winfo exists $w]}
    pdsend "b4-in -1"
    pdsend "$top clear"
    waitGUI
    check {![winfo exists $w] && ![array size ui]}
    puts stderr "LED-GUI-PASS"
}
after 650 {
    if {[catch ::ledtest::test message]} {puts stderr "LED-GUI-FAIL: $::errorInfo"}
    pdsend "pd quit"
}
