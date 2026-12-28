# upf's user-facing commands. A UPF file runs in an interpreter of its own,
# where every UPF command is an alias of upf::_dispatch, so its variables and
# procs don't touch the user's, and its commands don't hide Layout Engine's.

namespace eval upf {
    variable continue_on_error 0
    variable echo 0
    # This extension's directory: tcl/.. of this file.
    variable directory [file dirname [file dirname [file normalize [info script]]]]
}

# The test designs and their UPF (tests/data in the extension's source), for
# this extension's tests and its dependents'. In a project build (le test),
# not in a bundle.
proc upf::test_data {} {
    variable directory
    return [file join $directory tests data]
}

# Raises the error a SWIG command recorded when it returned non-zero.
proc upf::_check {status} {
    if {$status != 0} {
        error [upf_last_error_cmd]
    }
}

proc upf::_print_messages {} {
    puts -nonewline [upf_take_messages_cmd]
}

# The interpreter UPF runs in, made on first use.
proc upf::_interp {} {
    set child upf_commands
    if {![interp exists $child]} {
        interp create $child
        foreach name [upf_command_names_cmd] {
            interp alias $child $name {} ::upf::_dispatch $name
        }
        interp alias $child load_upf {} ::upf::_load load_upf
        interp alias $child load_upf_protected {} ::upf::_load load_upf_protected
        # A command that is neither UPF's nor Tcl's goes there for its error.
        interp alias $child unknown {} ::upf::_dispatch
        # A file must not end the user's session.
        interp alias $child exit {} ::upf::_exit
    }
    return $child
}

proc upf::_exit {args} {
    error "exit can't be used in UPF"
}

# file:line of the command running in the UPF interpreter, and, when that is
# inside a proc or a file that a proc loads, of the line outside any proc that led to it.
proc upf::_lines {} {
    set child upf_commands
    set lines {}
    for {set level [interp eval $child {info frame}]} {$level > 0} {incr level -1} {
        set frame [interp eval $child [list info frame $level]]
        if {![dict exists $frame file] || ![dict exists $frame line]} {
            continue
        }
        set in_proc [dict exists $frame proc]
        if {[llength $lines] == 0 || !$in_proc} {
            lappend lines "[dict get $frame file]:[dict get $frame line]"
        }
        if {!$in_proc} {
            break
        }
    }
    return $lines
}

# The lines as one text: "file:line" or "file:line (from file:line)".
proc upf::_source {} {
    lassign [upf::_lines] line from
    return [expr {$from eq {} ? $line : "$line (from $from)"}]
}

proc upf::_dispatch {name args} {
    variable continue_on_error
    variable echo
    set source [upf::_source]
    set command [list $name {*}$args]
    if {$echo} {
        puts $command
    }
    set status [upf_exec_cmd $source $continue_on_error $command]
    upf::_print_messages
    if {$status != 0} {
        error "[expr {$source eq {} ? {} : "$source: "}][upf_last_error_cmd]"
    }
    return [upf_last_result_cmd]
}

# load_upf: the command's own checks, then the file, once per scope.
proc upf::_load {name args} {
    variable continue_on_error
    set source [upf::_source]
    set scopes [lassign [upf::_dispatch $name {*}$args] file]
    if {$file eq ""} {
        # Skipped, or kept as part of a power model.
        return
    }
    # A relative name is from the working directory, else from the file loading it.
    set path $file
    if {![file exists $path] && [regexp {^(.*):\d+$} [lindex [upf::_lines] 0] -> from]} {
        set path [file join [file dirname $from] $file]
    }
    if {![file isfile $path] || ![file readable $path]} {
        set message "\[UPF-016\] $name: can't read $file"
        if {$continue_on_error} {
            puts "[expr {$source eq {} ? {} : "$source: "}]Warning: \[UPF-017\] skipped: $message"
            return
        }
        error "[expr {$source eq {} ? {} : "$source: "}]$message"
    }
    upf::_check [upf_scopes_cmd]
    lassign [upf_last_result_cmd] current root
    if {[llength $scopes] == 0} {
        upf::_run_file $path $current $root
    }
    foreach scope $scopes {
        upf::_run_file $path $scope $scope
    }
    return
}

# Runs a file with these scopes, and puts back the ones before it.
proc upf::_run_file {path current root} {
    variable depth
    upf::_check [upf_scopes_cmd]
    lassign [upf_last_result_cmd] old_current old_root
    # A file that loads itself would otherwise run until Tcl's own limit.
    if {[incr depth] > 100} {
        incr depth -1
        error "\[UPF-016\] $path: files are loaded more than 100 deep"
    }
    upf::_check [upf_set_scopes_cmd $current $root]
    set code [catch {interp eval upf_commands [list source $path]} result options]
    incr depth -1
    upf::_check [upf_set_scopes_cmd $old_current $old_root]
    if {$code == 1} {
        # A UPF command's error says where it is; for one of Tcl's own it's in the error info.
        if {![regexp {^[^\n]*:\d+: } $result] && [regexp {\(file "([^"]*)" line (\d+)\)} [dict get $options -errorinfo] -> file line]} {
            set result "$file:$line: $result"
        }
        error $result
    }
    upf::_check [upf_finish_file_cmd [file normalize $path]]
    upf::_print_messages
}

# Runs `script` with these settings, and puts back the ones before it.
proc upf::_with {continue print script} {
    variable continue_on_error
    variable echo
    variable depth
    set saved [list $continue_on_error $echo]
    set continue_on_error $continue
    set echo $print
    set depth 0
    set code [catch {
        upf::_check [upf_begin_cmd]
        upf::_interp
        uplevel 1 $script
    } result]
    upf::_print_messages
    lassign $saved continue_on_error echo
    if {$code == 1} {
        error $result
    }
    return $result
}

proc read_upf {args} {
    set usage "read_upf \[-help\] \[-scope instance\] \[-echo\] \[-continue_on_error\] file"
    if {[lsearch -exact $args "-help"] >= 0} {
        return "$usage - Reads a UPF file"
    }
    set scope ""
    set echo 0
    set continue 0
    set files {}
    for {set i 0} {$i < [llength $args]} {incr i} {
        set arg [lindex $args $i]
        switch -exact -- $arg {
            -scope {
                if {$i + 1 >= [llength $args]} {
                    error "read_upf: -scope needs an instance"
                }
                set scope [lindex $args [incr i]]
            }
            -echo { set echo 1 }
            -continue_on_error { set continue 1 }
            default {
                if {[string match -* $arg] && ![file exists $arg]} {
                    error "read_upf: unknown option $arg"
                }
                lappend files $arg
            }
        }
    }
    if {[llength $files] != 1} {
        error "read_upf: expected one UPF file"
    }
    set file [lindex $files 0]
    if {![file isfile $file] || ![file readable $file]} {
        error "read_upf: \[UPF-016\] can't read $file"
    }
    if {[catch {
        upf::_with $continue $echo {
            if {$scope ne ""} {
                upf::_check [upf_find_scope_cmd /[string trimleft $scope /]]
                set scope [upf_last_result_cmd]
            }
            upf::_run_file $file $scope $scope
        }
    } result]} {
        error "read_upf: $result"
    }
    return "upf_power_intent:upf"
}
register_command_help read_upf \
    "read_upf \[-help\] \[-scope instance\] \[-echo\] \[-continue_on_error\] file" \
    "Reads a UPF (IEEE 1801) file into the current design's power intent, making it if there is none, and returns it. The file runs in a Tcl interpreter of its own, so variables, loops, procs and source work and Layout Engine's own commands are untouched. The whole file is one undo step, and all or nothing: on an error, reported with its file and line, nothing it did is kept. A command that isn't UPF's is an error; a UPF command with no effect here is kept as a upf_command object, with a warning the first time. Docs: COMMANDS.md." \
    {
        {<file> {type file required 1 description {The UPF file}}}
        {-scope {type str required 0 description {Read it for this instance, as if it were the top design (default: the current design)}}}
        {-echo {type flag required 0 description {Print each UPF command as it runs}}}
        {-continue_on_error {type flag required 0 description {Report a failing UPF command (UPF-017) and go on, keeping the rest}}}
        {-help {type flag required 0 description {Show this usage message and return immediately}}}
    }

proc upf_eval {args} {
    if {[lsearch -exact $args "-help"] >= 0} {
        return "upf_eval \[-help\] script - Runs UPF commands"
    }
    if {[llength $args] != 1} {
        error "upf_eval: expected one script"
    }
    set script [lindex $args 0]
    if {[catch {upf::_with 0 0 {interp eval upf_commands $script}} result]} {
        error "upf_eval: $result"
    }
    return $result
}
register_command_help upf_eval \
    "upf_eval \[-help\] script" \
    "Runs a script of UPF commands on the current design's power intent and returns its result: one undo step, all or nothing. Commands run in the scope the last upf_eval left (set_scope), at first the top design. Variables and procs it defines stay for later upf_eval and read_upf calls. Docs: COMMANDS.md." \
    {
        {<script> {type str required 1 description {UPF commands, as Tcl}}}
        {-help {type flag required 0 description {Show this usage message and return immediately}}}
    }
