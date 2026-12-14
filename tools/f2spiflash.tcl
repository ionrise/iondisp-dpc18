# Read-only hunt for an SPI flash: bit-banged JEDEC ID (0xAB wake, then 0x9F) on every STM32F205 hardware-SPI pin set,
# with every other free pin as CS. A hit = ID that isn't 000000/FFFFFF.
array set base {A 0x40020000 B 0x40020400 C 0x40020800 D 0x40020C00}
proc bit {pin} { return [expr {1 << [string range $pin 1 end]}] }
proc bsrr {pin v} { global base; set n [string range $pin 1 end]; mww [expr {$base([string index $pin 0])+0x18}] [expr {$v ? (1<<$n) : (1<<($n+16))}] }
proc mode {pin m pull} { global base; set b $base([string index $pin 0]); set n [string range $pin 1 end]
    set r [read_memory $b 32 1]; mww $b [expr {($r & ~(3<<(2*$n))) | ($m<<(2*$n))}]
    set r [read_memory [expr {$b+12}] 32 1]; mww [expr {$b+12}] [expr {($r & ~(3<<(2*$n))) | ($pull<<(2*$n))}] }
proc rdpin {pin} { global base; return [expr {([read_memory [expr {$base([string index $pin 0])+0x10}] 32 1] >> [string range $pin 1 end]) & 1}] }
proc xfer {sck mosi miso out nin} {
    for {set i 7} {$i >= 0} {incr i -1} { bsrr $mosi [expr {($out>>$i)&1}]; bsrr $sck 1; bsrr $sck 0 }
    set v 0
    for {set i 0} {$i < $nin} {incr i} { bsrr $sck 1; set v [expr {($v<<1) | [rdpin $miso]}]; bsrr $sck 0 }
    return $v
}
set sets {
  {SPI2 B13 B14 B15} {SPI2 B10 B14 B15} {SPI2 B13 C2 C3} {SPI2 B10 C2 C3} {SPI2 B13 B14 C3} {SPI2 B13 C2 B15} {SPI2 B10 B14 C3} {SPI2 B10 C2 B15}
  {SPI1 A5 A6 B5} {SPI1 B3 B4 B5} {SPI1 A5 B4 B5} {SPI1 B3 A6 B5}
  {SPI3 C10 C11 C12} {SPI3 B3 B4 B5} {SPI3 C10 B4 B5} {SPI3 B3 C11 C12} {SPI3 C10 C11 B5} {SPI3 B3 B4 C12} {SPI3 C10 B4 C12} {SPI3 B3 C11 B5}
}
set allpins {A0 A1 A2 A3 A4 A5 A6 A8 A9 A10 A15 B0 B1 B2 B3 B4 B5 B6 B7 B8 B9 B10 B11 B12 B13 B14 B15 C5 C6 C7 C8 C9 C10 C11 C12 C13 D2}
proc flashhunt {} {
    global sets allpins
    halt
    mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x0F}]
    set hits 0
    foreach s $sets {
        lassign $s name sck miso mosi
        foreach p $allpins { if {$p ne $miso} { bsrr $p 1; mode $p 1 0 } }
        mode $miso 0 2
        bsrr $sck 0
        foreach cs $allpins {
            if {$cs eq $sck || $cs eq $miso || $cs eq $mosi} continue
            bsrr $cs 0; xfer $sck $mosi $miso 0xAB 0; bsrr $cs 1
            bsrr $cs 0; set id [xfer $sck $mosi $miso 0x9F 24]; bsrr $cs 1
            if {$id != 0 && $id != 0xFFFFFF} { echo [format "HIT %s SCK=%s MISO=%s MOSI=%s CS=%s  JEDEC=%06X" $name $sck $miso $mosi $cs $id]; incr hits }
        }
        echo "done $s"
        if {$hits > 0} break
    }
    echo "FLASHHUNT DONE hits=$hits"
}
