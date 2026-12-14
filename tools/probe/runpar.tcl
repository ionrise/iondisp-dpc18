set names {A0 A1 A2 A3 A4 A5 A6 A8 A9 A10 A15 B0 B1 B2 B3 B4 B5 B6 B7 B8 B9 B10 B11 B12 B13 B14 B15 C6 C7 C8 C9 C10 C11 C12 C13 D2}
proc nm {i} { global names; if {$i == 255} {return "-"}; return [lindex $names $i] }
proc pn {q} { global names; set x [concat $names {C5 C14 C15 A12}]; if {$q == 255} {return "-"}; return [lindex $x $q] }
proc runpar {bin tmo} {
    halt
    mww 0x20010000 0 6
    load_image $bin 0x20000000 bin
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    if {[catch {wait_halt $tmo}]} { halt; echo "TIMEOUT (stopped)" }
    set h [read_memory 0x20010000 32 6]
    echo [format "magic=%08x nhits=%d tests=%d done=%d np=%d" {*}[lrange $h 0 4]]
    set e [read_memory 0x20010018 16 12]
    echo [format "evidence A=%04x B=%04x C=%04x D=%04x | base_up %04x %04x %04x %04x | base_dn %04x %04x %04x %04x" {*}$e]
    for {set i 0} {$i < [lindex $h 1]} {incr i} {
        set a [expr {0x20010030 + $i*28}]
        set ab [read_memory $a 8 4]; set v [read_memory [expr {$a+4}] 16 12]
        echo [format "HIT pwr=%s lvl=%d low=%s,%s  drv A=%04x B=%04x C=%04x D=%04x  up %04x %04x %04x %04x  dn %04x %04x %04x %04x" [pn [lindex $ab 2]] [lindex $ab 3] [nm [lindex $ab 0]] [nm [lindex $ab 1]] {*}[lrange $v 8 11] {*}[lrange $v 0 7]]
    }
}
