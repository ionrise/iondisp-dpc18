# Backlight hunt: pull up one candidate pin at a time (input + pull-up, never driven), 1.5 s each.
array set base {A 0x40020000 B 0x40020400 C 0x40020800 D 0x40020C00}
proc pull {p n v} { global base; set a [expr {$base($p)+12}]; set r [read_memory $a 32 1]; mww $a [expr {($r & ~(3<<(2*$n))) | ($v<<(2*$n))}] }
proc blsweep {} {
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x0F}]
    set c {A0 A1 A2 A3 A5 A8 A9 A10 A12 A15 B0 B1 B2 B3 B4 B5 B6 B7 B8 B9 B10 B11 B12 B13 B14 B15 C6 C7 C8 C9 C11 C12 C13 D2}
    foreach pin $c {
        set p [string index $pin 0]; set n [string range $pin 1 end]
        echo ">>> P$pin pulled UP now"
        pull $p $n 1; sleep 1500; pull $p $n 0; sleep 300
    }
    echo "SWEEP DONE"
}
