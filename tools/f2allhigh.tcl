proc allhigh {} {
    global cand
    halt
    mww 0x40023830 0x8F
    mww 0x40020400 0
    foreach p [concat $cand C14 C15] { lvl $p 1; outp $p }
    echo "SET ODR C=[format %08x [read_memory 0x40020814 32 1]] A=[format %08x [read_memory 0x40020014 32 1]] MODER C=[format %08x [read_memory 0x40020800 32 1]]"
}
