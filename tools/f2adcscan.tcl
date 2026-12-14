# ADC1 scan of all analog pins (pins switched to analog for the read, then back to input). Prints raw counts and volts vs VDDA from VREFINT.
set chans {A0 0 A1 1 A2 2 A3 3 A4 4 A5 5 A6 6 A7 7 B0 8 B1 9 C0 10 C1 11 C2 12 C3 13 C4 14 C5 15 VREF 17}
array set gb {A 0x40020000 B 0x40020400 C 0x40020800}
proc conv {ch} {
    mww 0x40012034 $ch
    mww 0x40012008 [expr {0x1 | (1<<30)}]
    for {set i 0} {$i < 50} {incr i} { if {[read_memory 0x40012000 32 1] & 2} break }
    return [expr {[read_memory 0x4001204C 32 1] & 0xFFF}]
}
proc adcscan {} {
    global chans gb
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x7}]
    mww 0x40023844 [expr {[read_memory 0x40023844 32 1] | (1<<8)}]
    mww 0x40012304 [expr {(1<<23) | (3<<16)}]
    mww 0x4001200C 0x07FFFFFF; mww 0x40012010 0x3FFFFFFF
    mww 0x40012008 1; sleep 5
    set vr 0; for {set k 0} {$k < 4} {incr k} { set vr [expr {$vr + [conv 17]}] }; set vr [expr {$vr/4.0}]
    set vdda [expr {1.21*4095.0/$vr}]
    echo [format "VREFINT=%.0f  VDDA=%.3f V" $vr $vdda]
    foreach {pin ch} $chans {
        if {$pin eq "VREF"} continue
        set b $gb([string index $pin 0]); set n [string range $pin 1 end]
        set m [read_memory $b 32 1]; mww $b [expr {$m | (3<<(2*$n))}]
        sleep 2
        set v 0; for {set k 0} {$k < 4} {incr k} { set v [expr {$v + [conv $ch]}] }; set v [expr {$v/4.0}]
        mww $b $m
        echo [format "%-3s ch%-2d raw=%6.0f  %.3f V" $pin $ch $v [expr {$v*$vdda/4095.0}]]
    }
}
