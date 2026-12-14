# cansniff kbps: load the RAM listener and print every CAN frame. Ctrl-C to stop.
proc cansniff {kbps} {
    halt
    load_image C:/Users/honza/Documents/dpc18_backup/probe/cansniff.bin 0x20000000 bin
    mww 0x20010000 0xD0C1800C; mww 0x20010004 $kbps; mww 0x20010008 0; mww 0x2001000C 0
    reg xpsr 0x01000000; reg sp 0x20018000; reg pc 0x20000000
    resume
    sleep 500
    set st [read_memory 0x20010008 32 1]
    echo "CAN listener at $kbps kbit/s, state=$st (2 = synced to the bus, 3 = RX not recessive / no bus)"
    set seen 0; set last_esr -1; set tick 0
    while {1} {
        set h [read_memory 0x2001000C 32 1]
        while {$seen < $h} {
            set a [expr {0x20010020 + ($seen % 512) * 16}]
            lassign [read_memory $a 32 4] ri dt dl dh
            set dlc [expr {$dt & 0xF}]
            if {$ri & 4} { set id [format "%08X x" [expr {($ri >> 3) & 0x1FFFFFFF}]] } else { set id [format "     %03X s" [expr {($ri >> 21) & 0x7FF}]] }
            set bytes {}
            for {set k 0} {$k < $dlc} {incr k} { set w [expr {$k < 4 ? $dl : $dh}]; lappend bytes [format %02X [expr {($w >> (8*($k%4))) & 0xFF}]] }
            echo [format "%6d %s %s [%d] %s" $seen $id [expr {$ri & 2 ? "RTR" : "   "}] $dlc [join $bytes " "]]
            incr seen
        }
        incr tick
        if {$tick % 40 == 0} {
            set esr [read_memory 0x20010014 32 1]; set st [read_memory 0x20010008 32 1]; set ov [read_memory 0x20010010 32 1]
            if {$esr != $last_esr} { echo [format "-- state=%d ESR=%08X (TEC/REC/LEC) overruns=%d frames=%d" $st $esr $ov $h]; set last_esr $esr }
        }
        sleep 25
    }
}
