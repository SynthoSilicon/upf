# Damaged UPF files through read_upf: each is read or refused, and a refused
# one leaves nothing.

set data [file join [file dirname [file normalize [info script]]] .. data]
read_verilog -netlist -library lib [file join $data verilog cells.v] [file join $data verilog mv.v]
link
current_schematic [get_schematics -of design:lib/mv]

set in [open [file join $data upf mv.upf]]
set text [read $in]
close $in
set path [file join [expr {[info exists ::env(TMPDIR)] ? $::env(TMPDIR) : "/tmp"}] "upf_[pid]_damaged.upf"]
set refused 0
set accepted 0
expr {srand(7)}
set bytes [split "{}\[\]\"\\ -/.;$#\n0" ""]
for {set i 0} {$i < 150} {incr i} {
    set damaged $text
    for {set n 0} {$n < 1 + $i % 3} {incr n} {
        set at [expr {int(rand() * [string length $damaged])}]
        switch [expr {$i % 4}] {
            0 { set damaged [string replace $damaged $at [expr {$at + int(rand() * 12)}]] }
            1 { set damaged [string replace $damaged $at $at [lindex $bytes [expr {int(rand() * [llength $bytes])}]]] }
            2 { set damaged [string range $damaged 0 $at] }
            3 { set damaged "[string range $damaged 0 $at][lindex $bytes [expr {int(rand() * [llength $bytes])}]][string range $damaged $at end]" }
        }
    }
    set out [open $path w]
    puts -nonewline $out $damaged
    close $out
    if {[catch {read_upf $path} message]} {
        incr refused
        if {![string match "read_upf: *" $message]} {
            error "a message that doesn't name the command: $message"
        }
        if {[llength [get_upf_power_intents]] != 0} {
            error "a refused file left power intent: $message"
        }
    } else {
        incr accepted
        delete_upf_power_intent upf_power_intent:upf
    }
}
file delete $path
if {$refused < 30 || $accepted < 5} {
    error "refused $refused, accepted $accepted: the damage should do some of each"
}
