# D2 hunt: for candidate PB bit j (index i = 1..13): soft reset, sleep out, display on, then command 0x28|(1<<j) and i*10000 fill words.
set seq {}
set i 0
foreach j {1 2 4 6 7 8 9 10 11 12 13 14 15} {
    incr i
    lappend seq {0 0x0001} {2 130} {0 0x0011} {2 130} {0 0x0029} {2 20}
    lappend seq [list 0 [expr {0x28 | (1 << $j)}]] {3 0x0000} [list 1 [expr {$i * 10000}]]
}
lappend seq {0 0x0029}
