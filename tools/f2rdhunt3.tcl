# Triples: covers RD + CS + an active-low TFT power/reset switch. Waits 150 ms after the setup.
proc rdhunt3 {} {
    global cand
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x0F}]
    mww 0x40020400 0x00000000
    foreach p $cand { lvl $p 1; outp $p }
    sleep 150
    set n [llength $cand]
    for {set i 0} {$i < $n} {incr i} { for {set j [expr {$i+1}]} {$j < $n} {incr j} { for {set k [expr {$j+1}]} {$k < $n} {incr k} {
        test [list [lindex $cand $i] [lindex $cand $j] [lindex $cand $k]] } } }
    echo "RDHUNT3 DONE"
}
