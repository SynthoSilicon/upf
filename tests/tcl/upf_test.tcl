# read_upf and upf_eval on the two-domain design mv.

proc expect {what actual expected} {
    if {$actual ne $expected} {
        error "$what: expected \"$expected\", got \"$actual\""
    }
}
proc expect_error {what script pattern} {
    if {![catch {uplevel 1 $script} message]} {
        error "$what: expected an error, got \"$message\""
    }
    if {![string match $pattern $message]} {
        error "$what: expected an error like \"$pattern\", got \"$message\""
    }
}
proc write_file {name text} {
    global scratch
    set out [open [file join $scratch $name] w]
    puts $out $text
    close $out
    return [file join $scratch $name]
}

set data [file join [file dirname [file normalize [info script]]] .. data]
expect "test_data finds them" [file normalize [upf::test_data]] [file normalize $data]
set scratch [file join [expr {[info exists ::env(TMPDIR)] ? $::env(TMPDIR) : "/tmp"}] "upf_[pid]"]
file mkdir $scratch

expect_error "without a design" {upf_eval {create_supply_net VDD}} "upf_eval: \\\[UPF-001\\\]*"
read_verilog -netlist -library lib [file join $data verilog cells.v] [file join $data verilog mv.v]
link
current_schematic [get_schematics -of design:lib/mv]

# The whole file.
set before [info commands]
expect "read_upf returns the intent" [read_upf [file join $data upf mv.upf]] upf_power_intent:upf
expect "its commands aren't added to the session" [info commands create_power_domain] ""
expect "domains" [lsort [get_properties [get_upf_power_domains] .name]] {PD_AON PD_CORE}
expect "a domain's instances" [get_properties upf_power_domain:PD_CORE .cells] instance:u_core
expect "the switched net" [get_properties upf_supply_function:SS_CORE.power .net] upf_supply_net:VDD_SW
expect "the isolation strategy" [get_properties upf_isolation:PD_CORE.iso .instances] instance:u_aon/u_iso
expect "states" [lsort [get_properties [get_upf_power_states] .name]] {PD_CORE.RUN PD_CORE.SLEEP SS_AON.ON SS_CORE.OFF SS_CORE.ON}
expect "the file is noted" [file tail [lindex [get_properties upf_power_intent:upf .files] 0]] mv.upf
expect "nothing was unused" [llength [get_upf_commands]] 0
expect "where it came from" [string match "*mv.upf:*" [get_properties upf_power_domain:PD_CORE .source]] 1

# One undo step.
undo
expect "undone" [llength [get_upf_power_intents]] 0
redo
expect "redone" [llength [get_upf_power_domains]] 2
expect_error "reading it again" {read_upf [file join $data upf mv.upf]} "read_upf: *mv.upf:8: \\\[UPF-012\\\]*"
delete_upf_power_intent upf_power_intent:upf

# All or nothing, with the file and line.
set bad [write_file bad.upf "create_supply_net A\ncreate_supply_net B\nset x {\n1}\ncreate_supply_net A"]
expect_error "a failing command" {read_upf $bad} "read_upf: *bad.upf:5: \\\[UPF-012\\\] there is already a supply net A"
expect "nothing kept" [llength [get_upf_power_intents]] 0
read_upf -continue_on_error $bad
expect "the rest is kept" [get_properties [get_upf_supply_nets] .name] {A B}
undo
expect "one step" [llength [get_upf_power_intents]] 0

# A misspelt command stops the file, a UPF command that does nothing here doesn't.
set bad [write_file misspelt.upf "create_supply_net A\nbind_checker c\ncreate_suply_net B"]
expect_error "a misspelt command" {read_upf $bad} "read_upf: *misspelt.upf:3: \\\[UPF-006\\\] create_suply_net isn't a UPF command*"
expect "nothing kept of it" [llength [get_upf_power_intents]] 0
read_upf -continue_on_error $bad
expect "passed over" [list [get_properties [get_upf_supply_nets] .name] [get_properties [get_upf_commands] .command]] {A bind_checker}
undo
set bad [write_file tcl.upf "create_supply_net A\nset y \$nothing"]
expect_error "a Tcl error" {read_upf $bad} "read_upf: *tcl.upf:2: can't read \"nothing\"*"
set bad [write_file open.upf "create_supply_net A\nset y {"]
expect_error "an unfinished file" {read_upf $bad} "read_upf: *missing close-brace*"
expect_error "a missing file" {read_upf [file join $scratch none.upf]} "read_upf: \\\[UPF-016\\\]*"
expect_error "a directory" {read_upf $scratch} "read_upf: \\\[UPF-016\\\]*"
expect_error "exit" {upf_eval exit} "upf_eval: exit can't be used in UPF"

# Loading files: per scope, relative to the file, each with its own top.
file mkdir [file join $scratch sub]
write_file sub/block.upf "create_power_domain PD\ncreate_supply_net /VDD\nset_scope /"
write_file sub/mid.upf "load_upf block.upf -scope u_core\nload_upf block.upf -scope {u_aon}\ncreate_supply_net MID"
set top [write_file top.upf "set_scope u_aon\nset_scope /\nload_upf sub/mid.upf\nset_scope"]
set cwd [pwd]
cd $scratch
read_upf top.upf
cd $cwd
expect "domains of loaded files" [lsort [get_properties [get_upf_power_domains] .name]] {u_aon/PD u_core/PD}
expect "/ is the loaded file's scope" [lsort [get_properties [get_upf_supply_nets] .name]] {MID u_aon/VDD u_core/VDD}
expect "the scope is put back" [get_properties upf_power_intent:upf .current_scope] ""
expect "every file is noted" [llength [get_properties upf_power_intent:upf .files]] 4
undo
read_upf -scope u_core [file join $scratch sub block.upf]
expect "read_upf -scope" [get_properties [get_upf_power_domains] .name] u_core/PD
undo
expect_error "a bad -scope" {read_upf -scope nope [file join $scratch sub block.upf]} "read_upf: \\\[UPF-010\\\]*"
set loop [write_file loop.upf "load_upf loop.upf"]
expect_error "a file that loads itself" {read_upf $loop} "read_upf: *UPF-016*"
expect_error "a loaded file that isn't there" {upf_eval {load_upf nowhere.upf}} "upf_eval: \\\[UPF-016\\\]*"
read_upf -continue_on_error [write_file skips.upf "load_upf nowhere.upf\ncreate_supply_net GOES_ON"]
expect "a missing file can be skipped" [get_properties [get_upf_supply_nets] .name] GOES_ON
undo
expect "still nothing" [llength [get_upf_power_intents]] 0

# Where an object comes from: the lines of every command that changed it, and
# of the call when they are in a proc. A proc's load_upf still finds its file.
write_file sub/procs.upf "proc make {name} {\n    create_supply_net \$name\n}\nproc block {} {\n    load_upf inner.upf\n}"
write_file sub/inner.upf "create_supply_net INNER"
set called [write_file called.upf "load_upf sub/procs.upf\ncreate_supply_net PLAIN\nmake A\nblock\ncreate_power_domain PD\ncreate_supply_net A -reuse -domain PD"]
cd $scratch
read_upf called.upf
cd $cwd
proc where {net} { return [regsub -all {[^ (]*/} [get_properties upf_supply_net:$net .source] {}] }
expect "a plain command" [where PLAIN] called.upf:2
expect "in a proc, and changed later" [where A] "procs.upf:2 (from called.upf:3), called.upf:6"
expect "a file loaded by a proc" [where INNER] "inner.upf:1 (from called.upf:4)"
undo

# A failed load that the file catches puts the scope back.
write_file sub/fails.upf "set_scope b1_nope"
set catches [write_file catches.upf "catch {load_upf [file join $scratch sub fails.upf] -scope u_core}\ncreate_supply_net AFTER"]
read_upf $catches
expect "the scope after a caught failure" [get_properties [get_upf_supply_nets] .name] AFTER
undo

# upf_eval: its scope and variables stay.
expect "upf_eval's result" [upf_eval {set v 1; create_supply_net N}] N
upf_eval {set_scope u_core}
upf_eval {if {$v} {create_supply_net M}}
expect "in the scope it left" [lsort [get_properties [get_upf_supply_nets] .name]] {N u_core/M}
read_upf [write_file more.upf "create_supply_net T"]
expect "a file starts at the top" [get_upf_supply_nets T] upf_supply_net:T
expect "and doesn't move upf_eval" [upf_eval set_scope] /u_core
expect_error "an eval is all or nothing" {upf_eval {create_supply_net P; create_supply_net P}} "upf_eval: \\\[UPF-012\\\]*"
expect "so there is no P" [llength [get_upf_supply_nets */P]] 0
expect_error "objects are made by UPF only" {create_upf_supply_net -name X} "invalid command name*"

expect_error "arguments" {read_upf} "read_upf: expected one UPF file"
expect_error "an unknown option" {read_upf -nope x} "read_upf: unknown option -nope"
expect "help" [string match "read_upf *" [read_upf -help]] 1

file delete -force $scratch
