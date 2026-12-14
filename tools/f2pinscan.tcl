# STM32F2 pull-up/pull-down scan: every pin goes to input, then pull-up then pull-down, and IDR is read each time.
# floating = follows the pull (nothing or high impedance); ext HIGH/LOW = driven or strongly pulled externally.
# Skips PA13/PA14 (SWD).
set ports {A 0x40020000 B 0x40020400 C 0x40020800 D 0x40020C00 E 0x40021000 F 0x40021400 G 0x40021800 H 0x40021C00 I 0x40022000}
set skip(A) {13 14}
proc f2pinscan {} {
    global ports skip
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x1FF}]
    foreach {p base} $ports {
        set mask 0
        for {set i 0} {$i < 16} {incr i} {
            if {[info exists skip($p)] && [lsearch $skip($p) $i] >= 0} continue
            set mask [expr {$mask | (1<<$i)}]
        }
        set moder [read_memory $base 32 1]; set pupdr [read_memory [expr {$base+12}] 32 1]
        set m2 0; set pu 0; set pd 0
        for {set i 0} {$i < 16} {incr i} { if {$mask & (1<<$i)} { set m2 [expr {$m2 | (3<<(2*$i))}]; set pu [expr {$pu | (1<<(2*$i))}]; set pd [expr {$pd | (2<<(2*$i))}] } }
        mww $base [expr {$moder & ~$m2}]
        mww [expr {$base+12}] [expr {($pupdr & ~$m2) | $pu}]
        sleep 20
        set up [expr {[read_memory [expr {$base+16}] 32 1] & $mask}]
        mww [expr {$base+12}] [expr {($pupdr & ~$m2) | $pd}]
        sleep 20
        set dn [expr {[read_memory [expr {$base+16}] 32 1] & $mask}]
        mww [expr {$base+12}] [expr {$pupdr & ~$m2}]
        set fl {}; set hi {}; set lo {}; set odd {}
        for {set i 0} {$i < 16} {incr i} {
            if {!($mask & (1<<$i))} continue
            set u [expr {($up>>$i)&1}]; set d [expr {($dn>>$i)&1}]
            if {$u && !$d} {lappend fl $i} elseif {$u && $d} {lappend hi $i} elseif {!$u && !$d} {lappend lo $i} else {lappend odd $i}
        }
        echo "P$p floating: $fl | ext HIGH: $hi | ext LOW: $lo | odd: $odd"
    }
}
