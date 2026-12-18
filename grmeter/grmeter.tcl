# SPDX-License-Identifier: MIT
# Tk side of b4Lib/grmeter. No timers and no per-meter Tcl variables.
namespace eval ::b4gr {
    variable fields {width height scale receive label dx dy font size bg ink bars}
    variable opt
}

proc ::b4gr::calibrate {count tickList} {
    variable segments $count
    variable ticks $tickList
}

# Keep user-entered text a single literal symbol over Pd's message socket.
proc ::b4gr::encode {s} {
    if {$s eq ""} {return empty}
    binary scan [encoding convertto utf-8 $s] H* hex
    return @$hex
}

proc ::b4gr::decode {s} {
    if {$s eq "empty"} {return ""}
    if {[string index $s 0] ne "@"} {return $s}
    return [encoding convertfrom utf-8 [binary format H* [string range $s 1 end]]]
}

proc ::b4gr::erase {c id} {
    if {[winfo exists $c]} {$c delete $id}
}

proc ::b4gr::move {c id x y} {
    if {![winfo exists $c]} {return}
    lassign [$c coords $id.frame] left top
    if {$left ne ""} {$c move $id [expr {$x-$left}] [expr {$y-$top}]}
}

# Only this path runs during metering. Move the top edge of the unlit area.
proc ::b4gr::level {c id rows} {
    variable segments
    if {![winfo exists $c]} {return}
    lassign [$c coords $id.fill] x y right bottom
    if {$x eq ""} {return}
    set edge [expr {$y + round(($bottom-$y)*$rows/$segments)}]
    $c coords $id.mask $x $edge $right $bottom
}

proc ::b4gr::draw {c id x y z selected rows options} {
    variable ticks
    variable segments
    if {![winfo exists $c]} {return}
    $c delete $id
    lassign $options width height scale receive label dx dy family size bg ink bars
    set family [decode $family]
    if {$family eq "Pd" || $family eq ""} {
        set family [font actual TkFixedFont -family]
        if {[info exists ::font_family]} {set family $::font_family}
    }
    set right [expr {$x+$z*$width}]
    set bottom [expr {$y+$z*$height}]
    set l [expr {$x+2*$z}]
    set t [expr {$y+2*$z}]
    set r [expr {$right-2*$z}]
    set b [expr {$bottom-2*$z}]
    set border [expr {$selected ? "#205cda" : "#161616"}]
    if {$selected} {set ink $border}
    $c create rectangle $x $y $right $bottom -outline $border -width $z \
        -fill $bg -tags [list $id $id.frame]
    $c create rectangle $l $t $r $b -outline {} -fill $bars -tags [list $id $id.fill]
    $c create rectangle $l $t $r $b -outline {} -fill $bg -tags [list $id $id.mask]
    level $c $id $rows

    # Static one-pixel gaps stay in place as the mask moves underneath.
    for {set i 1} {$i < $segments} {incr i} {
        set edge [expr {$t+round(double($b-$t)*$i/$segments)}]
        $c create rectangle $l [expr {$edge-$z}] $r $edge -outline {} -fill $bg -tags $id
    }
    $c create rectangle $x $y [expr {$x+7*$z}] [expr {$y+2*$z}] \
        -fill $border -outline {} -tags $id

    if {$scale} {
        set f [list $family [expr {-min(11,max(8,($height-4)/11))*$z}]]
        # Digits need no descenders. Leave a small gap between adjacent labels.
        set line [expr {[font metrics $f -ascent]+$z}]
        set last [expr {$t-$line}]
        foreach {db row} $ticks {
            set pos [expr {$t+round(double($b-$t)*$row/$segments)}]
            $c create line [expr {$right+$z}] $pos [expr {$right+4*$z}] $pos \
                -fill $ink -width $z -tags $id
            # At compact heights omit crowded numbers, always retaining endpoints.
            if {$row != $segments && ($pos-$last < $line || $b-$pos < $line)} {continue}
            $c create text [expr {$right+6*$z}] $pos -anchor w -font $f \
                -text $db -fill $ink -tags [list $id $id.tick]
            set last $pos
        }
    }
    if {$label ne "empty"} {
        $c create text [expr {$x+$dx*$z}] [expr {$y+$dy*$z}] -anchor w \
            -text [decode $label] -font [list $family [expr {-$size*$z}]] \
            -fill $ink -tags [list $id $id.label]
    }
}

# The dialog uses a sample at -12 dB. Its redraws never touch the live meter.
proc ::b4gr::preview {w} {
    variable opt
    if {![winfo exists $w.colors.sample]} {return}
    set c $w.colors.sample
    set label $opt($w,label)
    if {$label eq ""} {set label GR}
    draw $c demo 12 23 1 0 18 \
        [list 18 98 $opt($w,scale) empty [encode $label] 0 -12 \
        [encode $opt($w,font)] 11 $opt($w,bg) $opt($w,ink) $opt($w,bars)]
    $w.colors.swatch configure -background $opt($w,$opt($w,key))
}

proc ::b4gr::setcolor {w color} {
    variable opt
    if {$color eq "" || ![winfo exists $w]} {return}
    set opt($w,$opt($w,key)) $color
    preview $w
}

proc ::b4gr::choose {w} {
    variable opt
    setcolor $w [tk_chooseColor -parent $w -initialcolor $opt($w,$opt($w,key))]
}

proc ::b4gr::apply {w close} {
    variable opt
    variable fields
    foreach k {width height dx dy size} lo {8 84 -4096 -4096 6} hi {512 2048 4096 4096 72} {
        set v [string trim $opt($w,$k)]
        if {![regexp {^-?[0-9]{1,6}$} $v] || [scan $v %d value] != 1 || $value < $lo || $value > $hi} {
            tk_messageBox -parent $w -icon warning -message "Enter a whole number from $lo to $hi for $k."
            return
        }
        set opt($w,$k) $value
    }
    set args {}
    foreach k $fields {
        set v $opt($w,$k)
        if {$k in {label receive font}} {
            if {[string length [encoding convertto utf-8 $v]] > 240 || [regexp {[[:cntrl:]]} $v]} {
                tk_messageBox -parent $w -icon warning -message "Use one line of up to 240 UTF-8 bytes for $k."
                return
            }
            set v [encode $v]
        }
        lappend args $v
    }
    pdsend [list $w _apply {*}$args]
    if {$close} {destroy $w}
}

proc ::b4gr::closed {w actual} {
    if {$w ne $actual} {return}
    variable opt
    array unset opt "$w,*"
}

proc ::b4gr::properties {w options} {
    variable fields
    variable opt
    if {[winfo exists $w]} {
        wm deiconify $w
        raise $w
        return
    }
    foreach k $fields v $options {
        if {$k in {label receive font}} {set v [decode $v]}
        set opt($w,$k) $v
    }
    set opt($w,key) bars
    toplevel $w
    wm title $w "Gain Reduction Meter Properties"
    wm resizable $w 0 0
    bind $w <Destroy> [list ::b4gr::closed $w %W]
    bind $w <Escape> [list destroy $w]
    bind $w <Return> [list ::b4gr::apply $w 1]
    ttk::frame $w.main -padding {4 2}
    ttk::labelframe $w.label -text "Label" -padding 8
    ttk::labelframe $w.colors -text "Colors" -padding 8
    ttk::frame $w.buttons
    pack $w.main $w.label $w.colors $w.buttons -side top -fill x -padx 10 -pady 5

    set f $w.main
    foreach k {width height} title {Width Height} column {0 2} {
        ttk::label $f.t$k -text $title
        ttk::entry $f.$k -textvariable ::b4gr::opt($w,$k) -width 6
        grid $f.t$k -row 0 -column $column -sticky w -padx 3
        grid $f.$k -row 0 -column [expr {$column+1}] -padx 5
    }
    ttk::checkbutton $f.scale -text "Scale" -variable ::b4gr::opt($w,scale) \
        -command [list ::b4gr::preview $w]
    grid $f.scale -row 0 -column 4 -sticky e -padx 5
    grid columnconfigure $f 4 -weight 1
    ttk::label $f.rx -text "Receive symbol"
    ttk::entry $f.receive -textvariable ::b4gr::opt($w,receive)
    grid $f.rx -row 1 -column 0 -columnspan 2 -sticky w -padx 3 -pady {10 0}
    grid $f.receive -row 1 -column 2 -columnspan 3 -sticky ew -padx 3 -pady {10 0}

    set f $w.label
    ttk::entry $f.text -textvariable ::b4gr::opt($w,label)
    grid $f.text -row 0 -column 0 -columnspan 4 -sticky ew -padx 3
    bind $f.text <KeyRelease> [list ::b4gr::preview $w]
    foreach k {dx dy size} title {"X offset" "Y offset" Size} row {1 1 2} col {0 2 2} {
        ttk::label $f.t$k -text $title
        ttk::entry $f.$k -textvariable ::b4gr::opt($w,$k) -width 6
        grid $f.t$k -row $row -column $col -sticky w -padx 3 -pady 4
        grid $f.$k -row $row -column [expr {$col+1}] -sticky ew -padx 3 -pady 4
    }
    ttk::combobox $f.font -textvariable ::b4gr::opt($w,font) -state readonly \
        -values [linsert [lsort -dictionary [font families]] 0 Pd] -width 16
    grid $f.font -row 2 -column 0 -columnspan 2 -sticky ew -padx {3 12}
    bind $f.font <<ComboboxSelected>> [list ::b4gr::preview $w]
    grid columnconfigure $f {1 3} -weight 1

    set f $w.colors
    ttk::frame $f.targets
    foreach k {bg ink bars} title {Background Label Bars} {
        ttk::radiobutton $f.targets.$k -text $title -variable ::b4gr::opt($w,key) \
            -value $k -command [list ::b4gr::preview $w]
        pack $f.targets.$k -side left -padx 5
    }
    grid $f.targets -row 0 -column 0 -columnspan 3 -sticky w -pady {0 7}
    ttk::button $f.choose -text "Compose color" -command [list ::b4gr::choose $w]
    frame $f.swatch -height 23 -width 65 -borderwidth 1 -relief sunken
    bind $f.swatch <Button-1> [list ::b4gr::choose $w]
    grid $f.choose -row 1 -column 0 -sticky ew -padx 3
    grid $f.swatch -row 1 -column 1 -sticky ew -padx 3
    ttk::frame $f.palette
    grid $f.palette -row 2 -column 0 -columnspan 2 -sticky ew -padx 2 -pady {7 0}
    set i 0
    foreach color {
        #ffffff #dedede #bdbdbd #ffbdbd #ffdbb0 #fff39a #bcf2b1 #9ee3ed #c4caff #edbcff
        #989898 #787878 #606060 #f04444 #ef8426 #efce21 #3dbd65 #28adc5 #5066da #b142d9
        #404040 #181818 #000000 #c53434 #92420d #81671b #23602c #14566a #263983 #63287f
    } {
        set cell $f.palette.c$i
        frame $cell -width 24 -height 19 -background $color -relief raised -borderwidth 1
        bind $cell <Button-1> [list ::b4gr::setcolor $w $color]
        grid $cell -column [expr {$i%10}] -row [expr {$i/10}] -sticky ew -padx 1 -pady 1
        grid columnconfigure $f.palette [expr {$i%10}] -weight 1
        incr i
    }
    grid columnconfigure $f 1 -weight 1
    canvas $f.sample -width 87 -height 132 -background white -highlightthickness 1 \
        -highlightbackground #989898
    grid $f.sample -row 1 -rowspan 2 -column 2 -padx {9 1}

    set f $w.buttons
    ttk::button $f.ok -text OK -command [list ::b4gr::apply $w 1] -default active
    ttk::button $f.apply -text Apply -command [list ::b4gr::apply $w 0]
    ttk::button $f.cancel -text Cancel -command [list destroy $w]
    pack $f.ok $f.apply $f.cancel -side right -padx 3 -pady 4
    preview $w
    focus $w.main.width
    $w.main.width selection range 0 end
}
