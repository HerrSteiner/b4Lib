# SPDX-License-Identifier: MIT
# Tk side of b4Lib/led. No polling, animation clock or per-float geometry work.
namespace eval ::b4led {
    variable ui
    variable drag
    variable opt
    variable fields {initial size shape a b ca cb receive}
    variable shapes {circle square up down left right}
    variable labels {Circle Square {Triangle up} {Triangle down} {Triangle left} {Triangle right}}
}

# Only this path runs while the incoming value changes.
proc ::b4led::color {c id rgb} {
    if {[winfo exists $c]} {$c itemconfigure $id.body -fill $rgb}
}

proc ::b4led::shape {c kind x y side rgb tags} {
    set r [expr {$x+$side}]
    set b [expr {$y+$side}]
    set u [expr {$x+$side*0.5}]
    set v [expr {$y+$side*0.5}]
    switch -- $kind {
        circle {set spec [list oval $x $y $r $b]}
        square {set spec [list rectangle $x $y $r $b]}
        up     {set spec [list polygon $u $y $r $b $x $b]}
        down   {set spec [list polygon $x $y $r $y $u $b]}
        left   {set spec [list polygon $x $v $r $y $r $b]}
        right  {set spec [list polygon $x $y $r $v $x $b]}
        default {return}
    }
    $c create {*}$spec -fill $rgb -outline {} -width 0 -tags $tags
}

proc ::b4led::cancel {c} {
    variable drag
    if {![info exists drag($c)]} {return}
    if {[winfo exists $c]} {$c delete b4led_preview}
    unset drag($c)
}

proc ::b4led::erase {id} {
    variable ui
    variable drag
    if {![info exists ui($id,c)]} {return}
    set c $ui($id,c)
    if {[info exists drag($c)] && [lindex $drag($c) 0] eq $id} {cancel $c}
    if {[winfo exists $c]} {$c delete $id}
    array unset ui "$id,*"
}

proc ::b4led::remove {id} {
    erase $id
    if {[winfo exists .$id]} {destroy .$id}
}

proc ::b4led::move {c id x y} {
    variable ui
    if {![winfo exists $c] || ![info exists ui($id,c)]} {return}
    $c move $id [expr {$x-$ui($id,x)}] [expr {$y-$ui($id,y)}]
    set ui($id,x) $x
    set ui($id,y) $y
}

proc ::b4led::editing {top} {
    return [expr {[info exists ::editmode($top)] && $::editmode($top)}]
}

proc ::b4led::mode {top} {
    set c [tkcanvas_name $top]
    if {![winfo exists $c]} {return}
    if {[editing $top]} {
        $c itemconfigure b4led_edit -state normal
    } else {
        cancel $c
        $c itemconfigure b4led_edit -state hidden
    }
}

# This bindtag only consumes an edit-mode drag on a selected LED's grip.
# Pd retains its own bindings for click, move, multi-select and patch cords.
proc ::b4led::grip {c action x y} {
    variable ui
    variable drag
    if {$action eq "start"} {
        if {![editing [winfo toplevel $c]]} {return 0}
        set tags [$c gettags current]
        if {"b4led_grip" ni $tags} {return 0}
        set id [lindex $tags 0]
        if {![info exists ui($id,c)]} {return 0}
        set drag($c) [list $id [$c canvasx $x] [$c canvasy $y]]
        return 1
    }
    if {![info exists drag($c)]} {return 0}
    lassign $drag($c) id startX startY
    if {![editing [winfo toplevel $c]] || ![info exists ui($id,c)]} {
        cancel $c
        return 1
    }
    # canvasx/y are logical units in Pd 0.57. Pd 0.56 reports device units.
    set dx [expr {[$c canvasx $x]-$startX}]
    set dy [expr {[$c canvasy $y]-$startY}]
    set delta [expr {abs($dx) >= abs($dy) ? $dx : $dy}]
    set z [expr {max(1,$ui($id,z))}]
    set n [expr {min(2048,max(8,$ui($id,size)+round(double($delta)/$z)))}]
    $c delete b4led_preview
    if {$action eq "end"} {
        unset drag($c)
        if {$n != $ui($id,size)} {pdsend [list $id _resize $n]}
    } else {
        set l $ui($id,x)
        set t $ui($id,y)
        set r [expr {$l+$n*$z}]
        set b [expr {$t+$n*$z}]
        $c create rectangle $l $t $r $b -dash {3 2} -width $z -outline #205cda \
            -tags b4led_preview
        $c create text [expr {$r+4}] $b -anchor w -fill #205cda -text $n \
            -tags b4led_preview
    }
    return 1
}
bind B4LedGrip <ButtonPress-1> {if {[::b4led::grip %W start %x %y]} break}
bind B4LedGrip <B1-Motion> {if {[::b4led::grip %W drag %x %y]} break}
bind B4LedGrip <ButtonRelease-1> {if {[::b4led::grip %W end %x %y]} break}
bind B4LedGrip <Escape> {::b4led::cancel %W}
bind B4LedMode <<EditMode>> {::b4led::mode %W}

proc ::b4led::draw {c id x y z size selected topLevel kind rgb} {
    variable ui
    erase $id
    if {![winfo exists $c]} {return}
    foreach k {c x y z size} {set ui($id,$k) [set $k]}
    set side [expr {$size*$z}]
    shape $c $kind $x $y $side $rgb [list $id $id.body]
    if {!$topLevel} {return}
    set top [winfo toplevel $c]
    if {"B4LedMode" ni [bindtags $top]} {
        bindtags $top [linsert [bindtags $top] 0 B4LedMode]
    }
    if {"B4LedGrip" ni [bindtags $c]} {
        bindtags $c [linsert [bindtags $c] 0 B4LedGrip]
    }
    set state [expr {[editing $top] ? "normal" : "hidden"}]
    set ink [expr {$selected ? "#205cda" : "#161616"}]
    $c create rectangle $x $y [expr {$x+7*$z}] [expr {$y+2*$z}] \
        -outline {} -fill $ink -state $state -tags [list $id b4led_edit]
    if {$selected} {
        set r [expr {$x+$side}]
        set b [expr {$y+$side}]
        $c create rectangle $x $y $r $b -width $z -outline $ink \
            -state $state -tags [list $id b4led_edit]
        $c create rectangle [expr {$r-4*$z}] [expr {$b-4*$z}] \
            [expr {$r+3*$z}] [expr {$b+3*$z}] -outline white -width $z \
            -fill $ink -state $state -tags [list $id b4led_edit b4led_grip]
    }
}

# Receive names cross the GUI socket as a single, literal UTF-8 token.
proc ::b4led::encode {s} {
    if {$s eq ""} {return empty}
    binary scan [encoding convertto utf-8 $s] H* hex
    return @$hex
}
proc ::b4led::decode {s} {
    if {$s eq "empty"} {return ""}
    if {[string index $s 0] ne "@"} {return $s}
    return [encoding convertfrom utf-8 [binary format H* [string range $s 1 end]]]
}

proc ::b4led::sync {id options} {
    variable fields
    variable opt
    variable shapes
    set w .$id
    if {![winfo exists $w]} {return}
    foreach k $fields v $options {
        if {$k eq "receive"} {set v [decode $v]}
        if {$k eq "shape"} {
            $w.main.shape current [lsearch -exact $shapes $v]
        } else {
            set opt($w,$k) $v
        }
    }
    preview $w
}

proc ::b4led::validColor {s} {
    return [regexp {^#[[:xdigit:]]{6}$} $s]
}

proc ::b4led::preview {w} {
    variable opt
    variable shapes
    if {![winfo exists $w]} {return}
    foreach k {ca cb} {
        set v [string trim $opt($w,$k)]
        if {![validColor $v]} {return}
        $w.range.sw$k configure -background $v
        scan $v "#%2x%2x%2x" r g b
        set rgb($k) [list $r $g $b]
    }
    set c $w.range.ramp
    set kind [lindex $shapes [$w.main.shape current]]
    $c delete all
    set width [winfo width $c]
    if {$width < 2} {set width [$c cget -width]}
    # No interpolation is defined for identical endpoints.
    if {[scan $opt($w,a) %f aValue] == 1 && [scan $opt($w,b) %f bValue] == 1
        && $aValue == $bValue} {
        shape $c $kind 12 9 20 [string trim $opt($w,ca)] sample
        $c create text 44 19 -anchor w -font TkDefaultFont -fill #202020 \
            -text "Equal values keep the LED at color A."
        return
    }
    for {set i 0} {$i < 9} {incr i} {
        set fill "#"
        foreach a $rgb(ca) b $rgb(cb) {
            append fill [format %02x [expr {round($a+($b-$a)*$i*0.125)}]]
        }
        shape $c $kind [expr {round(12+($width-44)*$i*0.125)}] 9 20 $fill sample
    }
}

proc ::b4led::choose {w k} {
    variable opt
    set v [string trim $opt($w,$k)]
    if {![validColor $v]} {set v [$w.range.sw$k cget -background]}
    set v [tk_chooseColor -parent $w -initialcolor $v -title "Choose LED color"]
    if {$v ne "" && [winfo exists $w]} {
        set opt($w,$k) $v
        preview $w
    }
}

proc ::b4led::warn {w text} {
    tk_messageBox -parent $w -icon warning -type ok -message $text
}

proc ::b4led::apply {w close} {
    variable fields
    variable opt
    variable shapes
    set size [string trim $opt($w,size)]
    if {![regexp {^[0-9]{1,4}$} $size] || [scan $size %d n] != 1 || $n < 8 || $n > 2048} {
        warn $w "Size must be a whole number from 8 to 2048 pixels."
        return
    }
    set opt($w,size) $n
    foreach k {a b initial} label {{Value A} {Value B} {Initial value}} {
        set v [string trim $opt($w,$k)]
        if {[string length $v] > 64 ||
            ![regexp {^[+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?$} $v] ||
            [scan $v %f value] != 1 || abs($value) == Inf ||
            ($opt($w,bits) == 32 && abs($value) > 3.40282356e38)} {
            warn $w "$label must be a finite number in the Pd float range."
            return
        }
        set opt($w,$k) $value
    }
    foreach k {ca cb} {
        set v [string trim $opt($w,$k)]
        if {![validColor $v]} {
            warn $w "Use six hexadecimal digits for each color, for example #ff4000."
            return
        }
        set opt($w,$k) [string tolower $v]
    }
    set name $opt($w,receive)
    if {[string length [encoding convertto utf-8 $name]] > 240 || [regexp {[[:cntrl:]]} $name]} {
        warn $w "Use a single line of up to 240 UTF-8 bytes for the receive symbol."
        return
    }
    set opt($w,shape) [lindex $shapes [$w.main.shape current]]
    set args {}
    foreach k $fields {
        set v $opt($w,$k)
        if {$k eq "receive"} {set v [encode $v]}
        lappend args $v
    }
    pdsend [list [string range $w 1 end] _apply {*}$args]
    if {$close} {destroy $w}
}

proc ::b4led::closed {w actual} {
    variable opt
    if {$actual eq $w} {array unset opt "$w,*"}
}

proc ::b4led::properties {id options bits} {
    variable opt
    variable labels
    set w .$id
    if {[winfo exists $w]} {
        wm deiconify $w
        raise $w
        return
    }
    set opt($w,bits) $bits
    toplevel $w
    wm title $w "LED Properties"
    wm resizable $w 0 0
    bind $w <Escape> [list destroy $w]
    bind $w <Return> [list ::b4led::apply $w 1]
    bind $w <Destroy> [list ::b4led::closed $w %W]

    ttk::frame $w.main -padding {2 4}
    ttk::labelframe $w.range -text "Range and colors" -padding {10 8}
    ttk::frame $w.input -padding {2 2}
    ttk::frame $w.buttons
    pack $w.main $w.range $w.input $w.buttons -side top -fill x -padx 12 -pady 6
    set f $w.main
    ttk::label $f.sz -text "Size (px)"
    ttk::entry $f.size -textvariable ::b4led::opt($w,size) -width 6
    ttk::label $f.sh -text "Shape"
    ttk::combobox $f.shape -state readonly -width 16 -values $labels
    grid $f.sz $f.size $f.sh $f.shape -padx 4 -sticky ew
    grid columnconfigure $f 2 -weight 1
    grid $f.sh -sticky e
    bind $f.shape <<ComboboxSelected>> [list ::b4led::preview $w]

    set f $w.range
    foreach k {a b} letter {A B} row {0 1} {
        ttk::label $f.l$k -text "Value $letter"
        ttk::entry $f.$k -textvariable ::b4led::opt($w,$k) -width 11
        ttk::label $f.lc$k -text "Color $letter"
        frame $f.swc$k -width 31 -height 23 -borderwidth 1 -relief sunken -cursor hand2
        ttk::entry $f.c$k -textvariable ::b4led::opt($w,c$k) -width 9
        ttk::button $f.pick$k -text "Choose..." -width 9 -command [list ::b4led::choose $w c$k]
        grid $f.l$k $f.$k $f.lc$k $f.swc$k $f.c$k $f.pick$k -row $row -padx 3 -pady 4 -sticky ew
        grid $f.lc$k -padx {14 3}
        bind $f.swc$k <Button-1> [list ::b4led::choose $w c$k]
        bind $f.c$k <KeyRelease> [list ::b4led::preview $w]
        bind $f.$k <KeyRelease> [list ::b4led::preview $w]
    }
    grid columnconfigure $f 1 -weight 1
    canvas $f.ramp -height 38 -width 340 -background #eeeeee \
        -highlightthickness 1 -highlightbackground #bdbdbd
    grid $f.ramp -row 2 -column 0 -columnspan 6 -padx 3 -pady {9 3} -sticky ew
    bind $f.ramp <Configure> [list ::b4led::preview $w]

    set f $w.input
    foreach k {initial receive} title {{Initial value} {Receive symbol}} {
        ttk::label $f.l$k -text $title
        ttk::entry $f.$k -textvariable ::b4led::opt($w,$k) -width 24
        grid $f.l$k $f.$k -sticky ew -padx 4 -pady 3
    }
    grid columnconfigure $f 1 -weight 1
    set f $w.buttons
    ttk::button $f.cancel -text Cancel -command [list destroy $w]
    ttk::button $f.apply -text Apply -command [list ::b4led::apply $w 0]
    ttk::button $f.ok -text OK -command [list ::b4led::apply $w 1] -default active
    pack $f.ok $f.apply $f.cancel -side right -padx 4 -pady {0 5}
    sync $id $options
    focus $w.main.size
    $w.main.size selection range 0 end
}
