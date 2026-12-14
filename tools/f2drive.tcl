# Drive pins as push-pull outputs: drive {A4 A7} 1 ; release {A4 A7} puts them back to input
array set base {A 0x40020000 B 0x40020400 C 0x40020800 D 0x40020C00}
proc setpin {pin lvl out} {
    global base; set p [string index $pin 0]; set n [string range $pin 1 end]; set b $base($p)
    if {$lvl} { mww [expr {$b+0x18}] [expr {1<<$n}] } else { mww [expr {$b+0x18}] [expr {1<<($n+16)}] }
    set m [read_memory $b 32 1]; mww $b [expr {($m & ~(3<<(2*$n))) | ($out<<(2*$n))}]
}
proc drive {lst lvl} { halt; mww 0x40023830 [expr {[read_memory 0x40023830 32 1] | 0x0F}]; foreach p $lst { setpin $p $lvl 1 }; echo "DRIVE $lvl: $lst" }
proc release {lst} { halt; foreach p $lst { setpin $p 0 0 }; echo "RELEASED: $lst" }
