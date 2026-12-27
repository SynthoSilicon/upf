# tests/data/util/tcl_lists.txt was captured from real Tcl; the C++ codec is
# tested against it (tcl_list_test.cpp). Checks the capture against this Tcl.

proc expect {what actual expected} {
    if {$actual ne $expected} {
        error "$what: expected \"$expected\", got \"$actual\""
    }
}

set f [open [file join [file dirname [file normalize [info script]]] .. data util tcl_lists.txt] r]
fconfigure $f -encoding utf-8
set n 0
while {[gets $f line] >= 0} {
    lassign [split $line "\t"] input canonical count
    set input [string map [list "\\\\" "\\" "\\n" "\n" "\\t" "\t"] $input]
    set canonical [string map [list "\\\\" "\\" "\\n" "\n" "\\t" "\t"] $canonical]
    expect "canonical form of {$input}" [list {*}$input] $canonical
    expect "length of {$input}" [llength $input] $count
    incr n
}
close $f
if {$n < 60} {
    error "only $n Tcl-list cases"
}
