# runwr lo hi {cmds} gap_ms revbits
proc runwr {lo hi cmds gap rev} {
    halt
    load_image C:/Users/honza/Documents/dpc18_backup/probe/wr.bin 0x20000000 bin
    mww 0x20010000 0xD0C18003; mww 0x20010004 $lo; mww 0x20010008 $hi; mww 0x2001000C [llength $cmds]
    mww 0x20010010 $gap; mww 0x20010014 $rev; mww 0x20010018 0
    set i 0; foreach c $cmds { mwb [expr {0x20010020 + $i}] $c; incr i }
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    if {[catch {wait_halt 60000}]} { halt; echo "TIMEOUT" }
    echo "done=[read_memory 0x20010018 32 1] ncombo=[read_memory 0x2001001C 32 1] range=$lo..$hi cmds=$cmds"
}
# runjobs {{lo hi type arg word} ...}   (no command list; just the jobs)
proc runjobs {jobs} {
    halt
    load_image C:/Users/honza/Documents/dpc18_backup/probe/wr.bin 0x20000000 bin
    mww 0x20010000 0xD0C18004; mww 0x20010004 0; mww 0x20010008 0; mww 0x2001000C 0
    mww 0x20010010 0; mww 0x20010014 0; mww 0x20010018 0
    mww 0x20010028 [llength $jobs]
    set i 0
    foreach jb $jobs { set a [expr {0x2001002C + $i*20}]; set k 0; foreach v $jb { mww [expr {$a + 4*$k}] $v; incr k }; incr i }
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    if {[catch {wait_halt 60000}]} { halt; echo "TIMEOUT" }
    echo "done=[read_memory 0x20010018 32 1] jobs=$jobs"
}
# round lo hi: full wake (0x11, 150 ms, 0x29) to every combo, then 0x28 only to [lo, hi)
proc round {lo hi} {
    halt
    load_image C:/Users/honza/Documents/dpc18_backup/probe/wr.bin 0x20000000 bin
    mww 0x20010000 0xD0C18005; mww 0x20010004 0; mww 0x20010008 100000; mww 0x2001000C 2
    mww 0x20010010 150; mww 0x20010014 0; mww 0x20010018 0
    mwb 0x20010020 0x11; mwb 0x20010021 0x29
    mww 0x20010028 1
    mww 0x2001002C $lo; mww 0x20010030 $hi; mww 0x20010034 1; mww 0x20010038 0x28; mww 0x2001003C 0
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    if {[catch {wait_halt 60000}]} { halt; echo "TIMEOUT" }
    echo "done=[read_memory 0x20010018 32 1] off-range=$lo..$hi"
}
proc runbin {bin} {
    halt
    mww 0x20010000 0 2
    load_image $bin 0x20000000 bin
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    if {[catch {wait_halt 30000}]} { halt; echo "TIMEOUT" }
    echo "magic=[format %08x [read_memory 0x20010000 32 1]] done=[read_memory 0x20010004 32 1]"
}
