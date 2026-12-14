# Find the TFT read strobe: all candidates driven high, then one or two pulled low; PB0-15 read with pull-down and pull-up.
# If PB does not follow the pulls, something (the TFT) drives the bus.
array set base {A 0x40020000 B 0x40020400 C 0x40020800 D 0x40020C00}
set cand {A0 A1 A2 A3 A4 A5 A6 A8 A9 A10 A15 C0 C1 C2 C3 C4 C5 C6 C7 C8 C9 C10 C11 C12 C13 D2}
proc pb {p} { return $p }
proc lvl {pin v} { global base; set n [string range $pin 1 end]; mww [expr {$base([string index $pin 0])+0x18}] [expr {$v ? (1<<$n) : (1<<($n+16))}] }
proc outp {pin} { global base; set b $base([string index $pin 0]); set n [string range $pin 1 end]; set m [read_memory $b 32 1]; mww $b [expr {($m & ~(3<<(2*$n))) | (1<<(2*$n))}] }
proc busread {} {
    mww 0x4002040C 0xAAAAAAAA; set d [read_memory 0x40020410 32 1]
    mww 0x4002040C 0x55555555; set u [read_memory 0x40020410 32 1]
    mww 0x4002040C 0xAAAAAAAA
    return [list [expr {$d & 0xFFFF}] [expr {$u & 0xFFFF}]]
}
proc test {lows} {
    foreach p $lows { lvl $p 0 }
    lassign [busread] d u
    foreach p $lows { lvl $p 1 }
    if {$d != 0 || $u != 0xFFFF} { echo [format "HIT low={%s}  pd=%04x pu=%04x" $lows $d $u] }
}
proc rdhunt {} {
    global cand
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x0F}]
    mww 0x40020400 0x00000000
    foreach p $cand { lvl $p 1; outp $p }
    lassign [busread] d u; echo [format "baseline pd=%04x pu=%04x" $d $u]
    foreach a $cand { test [list $a] }
    echo "singles done"
    set n [llength $cand]
    for {set i 0} {$i < $n} {incr i} { for {set j [expr {$i+1}]} {$j < $n} {incr j} { test [list [lindex $cand $i] [lindex $cand $j]] } }
    echo "RDHUNT DONE"
}
