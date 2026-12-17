# SPDX-License-Identifier: MIT
namespace eval ::b4eq5 {
    variable ui
    variable opt
    variable drag
}
proc ::b4eq5::fontspec {px} {
    return [list [font actual TkDefaultFont -family] [expr {-$px}]]
}
proc ::b4eq5::measure {id fontSize z} {
    set font [fontspec [expr {$fontSize*$z}]]
    set row [expr {int(ceil(double([font metrics $font -linespace])/$z))+10}]
    set strip [expr {$row-2}]
    set lab [expr {max([font measure $font Bypass],[font measure $font Spect.])}]
    set minHeight [expr {2*(int(ceil(double($lab)/$z))+$strip+12)}]
    set widths {}
    foreach s {{Band 5} {Freq 20000.0 Hz} {dB +24.0} {Q 30.00} {Type High-pass}} {
        lappend widths [expr {int(ceil(double([font measure $font $s])/$z))+22}]
    }
    pdsend [list $id _metrics $fontSize $z $strip $row $minHeight {*}$widths]
}
proc ::b4eq5::hide {id} {
    variable ui
    variable drag
    if {[info exists ui($id,c)] && [winfo exists $ui($id,c)]} {
        $ui($id,c) delete $id
        if {[info exists drag($ui($id,c))] && $drag($ui($id,c)) eq $id} {
            unset drag($ui($id,c))
            $ui($id,c) delete ${id}_preview
        }
    }
    array unset ui "$id,*"
}
proc ::b4eq5::remove {id} {
    variable opt
    hide $id
    catch {destroy .$id}
    array unset opt "$id,*"
}
proc ::b4eq5::move {id x y} {
    variable ui
    if {![info exists ui($id,c)]} return
    $ui($id,c) move $id [expr {$x-$ui($id,x)}] [expr {$y-$ui($id,y)}]
    set ui($id,x) $x
    set ui($id,y) $y
}

# Intercept only the small triangular grip. All other clicks and drags use
# Pd's normal canvas bindings, including edit mode, cords and graph-on-parent.
proc ::b4eq5::grip {c action x y} {
    variable ui
    variable drag
    if {$action eq "start"} {
        if {![regexp {^(b4eq5_[0-9]+)_grip$} [lindex [$c gettags current] 1] -> id]} {return 0}
        set drag($c) $id
        set ui($id,dx) [expr {$ui($id,w)*$ui($id,z)+$ui($id,x)-[$c canvasx $x]}]
        set ui($id,dy) [expr {$ui($id,h)*$ui($id,z)+$ui($id,y)-[$c canvasy $y]}]
        return 1
    }
    if {![info exists drag($c)]} {return 0}
    set id $drag($c)
    set ox $ui($id,x)
    set oy $ui($id,y)
    set z $ui($id,z)
    set w [expr {max($ui($id,minw),min(4096,round(([$c canvasx $x]-$ox+$ui($id,dx))/$z)))}]
    set h [expr {max($ui($id,minh),min(2160,round(([$c canvasy $y]-$oy+$ui($id,dy))/$z)))}]
    $c delete ${id}_preview
    if {$action eq "end"} {
        unset drag($c)
        pdsend [list $id size $w $h]
    } else {
        $c create rectangle $ox $oy [expr {$ox+$w*$z}] [expr {$oy+$h*$z}] \
            -dash {4 3} -outline $ui($id,fg) -tags ${id}_preview
    }
    return 1
}
bind B4EqGrip <ButtonPress-1> {if {[::b4eq5::grip %W start %x %y]} break}
bind B4EqGrip <B1-Motion> {if {[::b4eq5::grip %W drag %x %y]} break}
bind B4EqGrip <ButtonRelease-1> {if {[::b4eq5::grip %W end %x %y]} break}

proc ::b4eq5::background {c id x y z fs channels high sizes colors} {
    variable ui
    if {![winfo exists $c]} return
    if {[lsearch -exact [bindtags $c] B4EqGrip]<0} {
        bindtags $c [linsert [bindtags $c] 0 B4EqGrip]
    }
    $c delete $id
    lassign $colors bg fg grid left right
    lassign $sizes width height strip row
    set w [expr {int($width)}]
    set h [expr {int($height)}]
    set font [fontspec [expr {$fs*$z}]]
    set axisFont [fontspec [expr {max(7,round($fs*0.79))*$z}]]
    set bottom [expr {$h-$row}]
    set start [expr {$strip+7}]
    set span [expr {$w-7-$start}]
    set depth [expr {$bottom-14}]
    foreach key {c x y z w h bg fg start span depth} {set ui($id,$key) [set $key]}
    set ui($id,minh) [expr {$row+2*(ceil(double(max([font measure $font Bypass],[font measure $font Spect.]))/$z)+$strip+12)}]
    $c create rectangle 0 0 $w $h -fill $bg -outline $fg -width $z -tags [list $id ${id}_border]
    # The static grid and legend are built once per geometry or style change.
    foreach db {-18 -12 -6 0 6 12 18} {
        set yy [expr {7+(24-$db)*$depth/48.0}]
        $c create line $strip $yy $w $yy -fill $grid -width $z -tags $id
        if {$db%12==0} {
            $c create text [expr {$w-3}] $yy -anchor se -font $axisFont -fill $grid \
                -text [format %+d $db] -tags $id
        }
    }
    set last -100
    foreach f {20 30 40 50 60 70 80 90 100 200 300 400 500 600 700 800 900 1000 2000 3000 4000 5000 6000 7000 8000 9000 10000 20000} {
        if {$f>$high} break
        set xx [expr {$start+$span*log($f/20.0)/log($high/20.0)}]
        $c create line $xx 0 $xx $bottom -fill $grid -width $z -tags $id
        if {$f in {20 50 100 200 500 1000 2000 5000 10000 20000} && $xx-$last>2.2*$fs} {
            set label $f
            if {$f>=1000} {set label "[expr {$f/1000}]k"}
            set pos [expr {max($start+$fs*0.4,min($w-$fs*1.1,$xx))}]
            $c create text $pos [expr {$bottom-2}] -anchor s -text $label -font $axisFont -fill $grid -tags $id
            set last $pos
        }
    }
    $c create line $strip 0 $strip $bottom -fill $fg -width $z -tags $id
    $c create line 0 $bottom $w $bottom -fill $fg -width $z -tags $id
    $c create line 0 [expr {$bottom/2}] $strip [expr {$bottom/2}] -fill $fg -width $z -tags $id
    set i 0
    foreach title {Spect. Bypass} {
        set yy [expr {($i+0.5)*$bottom/2}]
        set side [expr {max(8,$fs-1)}]
        set mid [expr {$strip/2}]
        set cb [expr {$yy-[font measure $font $title]/(2.0*$z)-3}]
        $c create rectangle [expr {$mid-$side/2}] [expr {$cb-$side}] [expr {$mid+$side/2}] $cb \
            -fill $bg -outline $fg -width $z -tags [list $id ${id}_switch$i]
        $c create text $mid [expr {$yy+($side+4)/2}] -font $font -text $title \
            -angle 90 -fill $fg -tags $id
        incr i
    }
    set edge [expr {$w-18}]
    set mid [expr {$bottom+($row-3)/2}]
    for {set i 4} {$i>=0} {incr i -1} {
        set width [lindex $sizes [expr {4+$i}]]
        set edge [expr {$edge-$width}]
        $c create line $edge $bottom $edge $h -fill $fg -width $z -tags $id
        $c create text [expr {$edge+5}] $mid -anchor w -font $font -fill $fg -tags [list $id ${id}_field$i]
        if {$i>0} {
            set xx [expr {$edge+$width-9}]
            foreach dir {-1 1} {
                set yy [expr {$mid+2*$dir}]
                $c create polygon [expr {$xx-3}] $yy [expr {$xx+3}] $yy $xx [expr {$yy+4*$dir}] \
                    -fill $fg -tags [list $id ${id}_arrow$i]
            }
        }
    }
    set ui($id,minw) [expr {$w-$edge+$strip+4}]
    foreach ch {0 1} color [list $left $right] {
        if {$ch<$channels} {
            $c create line 0 0 0 0 -fill $color -width [expr {1.5*$z}] -state hidden -tags [list $id ${id}_trace$ch]
        }
    }
    $c create line 0 0 0 0 -fill $fg -width [expr {1.6*$z}] -tags [list $id ${id}_response]
    for {set i 0} {$i<5} {incr i} {
        $c create oval 0 0 0 0 -fill $bg -outline $fg -width [expr {1.5*$z}] -tags [list $id ${id}_dot$i]
    }
    foreach top {1 0} {
        set n [expr {$channels+($top ? 5 : 1)}]
        set yy [expr {$top ? 0 : $h-3}]
        for {set i 0} {$i<$n} {incr i} {
            set xx [expr {int(($w-7)*$i/($n-1))}]
            $c create rectangle $xx $yy [expr {$xx+7}] [expr {$yy+3}] -outline $fg \
                -width $z -fill [expr {$i<$channels ? $fg : $bg}] -tags $id
        }
    }
    $c create polygon [expr {$w-17}] [expr {$h-5}] [expr {$w-2}] [expr {$h-20}] \
        [expr {$w-2}] [expr {$h-5}] -fill $fg -tags [list $id ${id}_grip]
    $c scale $id 0 0 $z $z
    $c move $id $x $y
    catch {$c raise cord}
}
proc ::b4eq5::plot {id item values max} {
    variable ui
    set z $ui($id,z)
    set x [expr {$ui($id,x)+$z*$ui($id,start)}]
    set y [expr {$ui($id,y)+$z*(7+$ui($id,depth))}]
    set step [expr {double($z*$ui($id,span))/([llength $values]-1)}]
    set dy [expr {double($z*$ui($id,depth))/$max}]
    set coords {}
    foreach value $values {
        lappend coords $x [expr {$y-$dy*$value}]
        set x [expr {$x+$step}]
    }
    $ui($id,c) coords ${id}_$item $coords
}
proc ::b4eq5::trace {id left right} {
    variable ui
    if {![info exists ui($id,c)]} return
    foreach ch {0 1} data [list $left $right] {
        if {$data eq ""} continue
        binary scan [binary format H* $data] cu* values
        plot $id trace$ch $values 255
        $ui($id,c) itemconfigure ${id}_trace$ch -state normal
    }
}
proc ::b4eq5::controls {id band enabled bypass marked type hz db q dots curve} {
    variable ui
    if {![info exists ui($id,c)]} return
    foreach key {c x y z fg bg} {set $key $ui($id,$key)}
    $c itemconfigure ${id}_border -outline [expr {$marked ? "#1766fc" : $fg}]
    foreach i {0 1} on [list $enabled $bypass] {
        $c itemconfigure ${id}_switch$i -fill [expr {$on ? $fg : $bg}]
        if {!$enabled} {$c itemconfigure ${id}_trace$i -state hidden}
    }
    set label [dict get {ls Low-shelf hp High-pass peak Bell hs High-shelf lp Low-pass} $type]
    set gain [format {dB %+.1f} $db]
    if {$type in {hp lp}} {set gain {dB —}}
    set fields [list "Band [expr {$band+1}]" [format {Freq %.1f Hz} $hz] $gain [format {Q %.2f} $q] "Type $label"]
    for {set i 0} {$i<5} {incr i} {
        $c itemconfigure ${id}_field$i -text [lindex $fields $i]
        lassign [lrange $dots [expr {3*$i}] [expr {3*$i+2}]] u v active
        set cx [expr {$x+$z*$u}]
        set cy [expr {$y+$z*$v}]
        set r [expr {5*$z}]
        $c coords ${id}_dot$i [expr {$cx-$r}] [expr {$cy-$r}] [expr {$cx+$r}] [expr {$cy+$r}]
        $c itemconfigure ${id}_dot$i -fill [expr {$i==$band ? $fg : $bg}] -dash [expr {$active ? "" : "2 2"}]
    }
    $c itemconfigure ${id}_arrow2 -state [expr {$type in {lp hp} ? "hidden" : "normal"}]
    $c itemconfigure ${id}_arrow4 -state [expr {$type eq "peak" ? "hidden" : "normal"}]
    $c raise ${id}_dot$band
    $c itemconfigure ${id}_response -dash [expr {$bypass ? "4 3" : ""}]
    set values {}
    foreach word [regexp -all -inline {...} $curve] {lappend values [scan $word %x]}
    plot $id response $values 4095
}
proc ::b4eq5::choose {id key} {
    variable opt
    set value [tk_chooseColor -parent .$id -initialcolor $opt($id,$key)]
    if {$value ne ""} {
        set opt($id,$key) $value
        .$id.b$key configure -background $value
    }
}
proc ::b4eq5::commit {id close} {
    variable opt
    set args {}
    foreach key {width height font fps} min {1 1 8 1} max {4096 2160 32 60} {
        set v $opt($id,$key)
        if {![string is integer -strict $v] || $v<$min || $v>$max} {
            tk_messageBox -parent .$id -message "Enter $key between $min and $max." -icon error
            return
        }
        lappend args [expr {int($v)}]
    }
    foreach key {bg fg grid left right} {
        set v $opt($id,$key)
        if {![regexp {^#[0-9a-fA-F]{6}$} $v]} {
            tk_messageBox -parent .$id -message "Use #RRGGBB for each colour." -icon error
            return
        }
        .$id.b$key configure -background $v
        lappend args $v
    }
    pdsend [list $id _apply {*}$args]
    if {$close} {destroy .$id}
}
proc ::b4eq5::properties {id width height font fps colors} {
    variable opt
    set w .$id
    if {[winfo exists $w]} {raise $w; return}
    toplevel $w
    wm title $w "eq5~ Properties"
    wm resizable $w 0 0
    set row 0
    foreach key {width height font fps bg fg grid left right} \
            title {{Width (px)} {Height (px)} {Font (8–32 px)} {Spectrum (1–60 fps)} Background Foreground {Graph and legend} {Mono / left trace} {Right trace}} \
            value [list $width $height $font $fps {*}$colors] {
        set opt($id,$key) $value
        ttk::label $w.l$key -text $title
        ttk::entry $w.e$key -width 11 -textvariable ::b4eq5::opt($id,$key)
        grid $w.l$key -row $row -column 0 -padx 10 -pady 4 -sticky w
        grid $w.e$key -row $row -column 1 -padx 4 -pady 4 -sticky ew
        if {$row>=4} {
            button $w.b$key -background $value -text "…" -width 3 -command [list ::b4eq5::choose $id $key]
            grid $w.b$key -row $row -column 2 -padx 8
        }
        incr row
    }
    ttk::frame $w.actions
    grid $w.actions -row $row -column 0 -columnspan 3 -pady 10 -padx 8
    ttk::button $w.actions.cancel -text Cancel -command [list destroy $w]
    ttk::button $w.actions.apply -text Apply -command [list ::b4eq5::commit $id 0]
    ttk::button $w.actions.ok -text OK -command [list ::b4eq5::commit $id 1]
    pack $w.actions.cancel $w.actions.apply $w.actions.ok -side left -padx 3
    bind $w <Escape> [list destroy $w]
    bind $w <Return> [list ::b4eq5::commit $id 1]
}
