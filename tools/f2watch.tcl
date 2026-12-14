# Live pin watcher for tracing the TFT connector: all pins inputs with pull-up (except SWD PA13/14 and backlight PA7).
# Touch a connector pad with a wire to GND: the MCU pin that goes LOW is printed. Ctrl-C to stop.
proc watch {} {
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x8F}]
    # GPIOA: keep PA7 output and PA13/14 SWD; everything else input pull-up
    set m [read_memory 0x40020000 32 1]; mww 0x40020000 [expr {$m & ((3<<14)|(3<<26)|(3<<28))}]
    set p [read_memory 0x4002000C 32 1]; mww 0x4002000C [expr {($p & ((3<<26)|(3<<28))) | (0x55555555 & ~((3<<14)|(3<<26)|(3<<28)))}]
    foreach b {0x40020400 0x40020800 0x40020C00} { mww $b 0; mww [expr {$b+12}] 0x55555555 }
    set names {A B C D}
    set bases {0x40020000 0x40020400 0x40020800 0x40020C00}
    set prev {}
    foreach b $bases { lappend prev [expr {[read_memory [expr {$b+16}] 32 1] & 0xFFFF}] }
    echo "rest: A=[format %04x [lindex $prev 0]] B=[format %04x [lindex $prev 1]] C=[format %04x [lindex $prev 2]] D=[format %04x [lindex $prev 3]]  (bits that are 0 here are pulled low externally)"
    echo "WATCHING - touch pads to GND now"
    while {1} {
        set cur {}
        foreach b $bases { lappend cur [expr {[read_memory [expr {$b+16}] 32 1] & 0xFFFF}] }
        for {set i 0} {$i < 4} {incr i} {
            set ch [expr {[lindex $cur $i] ^ [lindex $prev $i]}]
            for {set n 0} {$n < 16} {incr n} {
                if {$ch & (1<<$n)} { echo "P[lindex $names $i]$n -> [expr {([lindex $cur $i]>>$n)&1 ? "HIGH" : "LOW"}]" }
            }
        }
        set prev $cur
        sleep 50
    }
}
