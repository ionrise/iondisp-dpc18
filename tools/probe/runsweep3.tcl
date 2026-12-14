proc sweep {} {
    halt
    load_image C:/Users/honza/Documents/dpc18_backup/probe/sweep3.bin 0x20000000 bin
    mww 0x20010004 0
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    set last 0
    for {set t 0} {$t < 600} {incr t} {
        sleep 200
        lassign [read_memory 0x20010000 32 4] m d c p
        if {$c != $last} { echo "combo $c"; set last $c }
        if {$d == 1} { echo "SWEEP DONE"; return }
    }
    echo "TIMEOUT combo=$last"
}
