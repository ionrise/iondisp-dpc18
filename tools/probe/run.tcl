# usage: openocd -f ../tools/openocd-stm32f2-stlink.cfg -f run.tcl -c "init; runprobe probe_fast.bin 60000; shutdown"
proc runprobe {bin tmo} {
    halt
    mww 0x20010000 0 6
    load_image $bin 0x20000000 bin
    reg xpsr 0x01000000
    reg sp 0x20018000
    reg pc 0x20000000
    resume
    if {[catch {wait_halt $tmo}]} { halt; echo "TIMEOUT (stopped)" }
    set h [read_memory 0x20010000 32 6]
    echo [format "magic=%08x idle=%d nhits=%d tests=%d done=%d np=%d" {*}$h]
    set n [lindex $h 2]
    for {set i 0} {$i < $n} {incr i} {
        set a [expr {0x20010018 + $i*28}]
        set b [read_memory $a 8 5]; set m [read_memory [expr {$a+8}] 16 4]; set bits [read_memory [expr {$a+16}] 32 1]
        echo [format "HIT sck=%d sda=%d cs=%d dc=%d cmd=%02x  moved A=%04x B=%04x C=%04x D=%04x sda_bits=%08x" {*}$b {*}$m $bits]
    }
}
proc dumpres {} {
    halt
    set h [read_memory 0x20010000 32 6]
    echo [format "magic=%08x idle=%d nhits=%d tests=%d done=%d np=%d" {*}$h]
    for {set i 0} {$i < [lindex $h 2]} {incr i} {
        set a [expr {0x20010018 + $i*28}]
        set b [read_memory $a 8 5]; set m [read_memory [expr {$a+8}] 16 4]; set bits [read_memory [expr {$a+16}] 32 1]
        echo [format "HIT sck=%d sda=%d cs=%d dc=%d cmd=%02x  moved A=%04x B=%04x C=%04x D=%04x sda_bits=%08x" {*}$b {*}$m $bits]
    }
}
