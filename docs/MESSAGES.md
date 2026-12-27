# upf messages

An error stops the file (or script), and nothing it did is kept, unless
`upf_read -continue_on_error` skips the command. A warning is printed and
reading goes on. Both start with the file and line of the command.

| Id | Kind | When | What to do |
|---|---|---|---|
| UPF-001 | error | There is no current design with a netlist, or the power intent is another design's | Read and link the netlist and make its schematic current (`current_schematic`), or delete the old intent |
| UPF-002 | error | A command has an option it doesn't know | Options must be written in full, as the standard has them |
| UPF-003 | error | A value isn't what the option takes, or a list is malformed | |
| UPF-004 | error | A required option, value or argument is missing | |
| UPF-005 | error | An option is given twice, there is an argument too many, or two options exclude each other | |
| UPF-006 | error | A command is neither UPF's nor Tcl's | Check its spelling. A tool's own command can be left out with Tcl's `if`, or passed over with `-continue_on_error` |
| UPF-007 | warning | A UPF command has no effect here. It is kept as a `upf_command` | Once per read for each command |
| UPF-008 | warning | An option has no effect here | Once per read for each command and option |
| UPF-009 | warning | `upf_version` names a version other than 1.0 to 4.0 | |
| UPF-010 | error | The design has no such instance, pin, port or net, or a scope has no netlist | Names are relative to the current scope; `/` is the top |
| UPF-011 | error | There is no such domain, supply, set, strategy or other UPF object | It must be made by an earlier command |
| UPF-012 | error | There is already an object with that name, or a strategy already has that control signal | To read a file again, delete the intent first |
| UPF-013 | error | A supply is given two different meanings, or supply sets stand for each other in a loop | |
| UPF-014 | warning | `set_design_top` names another design | |
| UPF-015 | warning | A power state's supply expression isn't comparisons joined by `&&` | The text is kept, without `upf_state_term` objects |
| UPF-016 | error | A file can't be read, or files load each other more than 100 deep | |
| UPF-017 | warning | `-continue_on_error` skipped a command that failed | |
| UPF-018 | error | The database refused an edit | |
| UPF-019 | warning | A file ends inside `begin_power_model` | The model ends with the file |
