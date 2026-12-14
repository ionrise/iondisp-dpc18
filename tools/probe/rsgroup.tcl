# Commands with the candidate RS group low, data with it high. Group = PA4 PA5 PC14 PC15 (value = port*16 + pin).
set G {0x04 0x05 0x2E 0x2F}
proc glow {} { global G; return [lmap p $G {list 5 $p}] }
proc ghigh {} { global G; return [lmap p $G {list 4 $p}] }
proc gc {cmd args} { set r [concat [glow] [list [list 0 $cmd]] [ghigh]]; foreach a $args { lappend r [list 1 $a] }; return $r }
