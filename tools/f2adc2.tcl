# All ADC pins to analog first, 300 ms settle (no left-over charge from earlier driving), then read.
proc adc2 {} {
    global chans gb
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x7}]
    foreach {pin ch} $chans { if {$pin eq "VREF" || $pin eq "A7"} continue; set b $gb([string index $pin 0]); set n [string range $pin 1 end]
        set m [read_memory $b 32 1]; mww $b [expr {$m | (3<<(2*$n))}]; set pu [read_memory [expr {$b+12}] 32 1]; mww [expr {$b+12}] [expr {$pu & ~(3<<(2*$n))}] }
    sleep 300
    adcscan
}
