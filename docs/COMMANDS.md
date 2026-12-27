# upf commands

## Tcl commands

- `upf_read [-scope instance] [-echo] [-continue_on_error] file` reads a UPF
  file into the current design's power intent and returns
  `upf_power_intent:upf`. It starts at the top design, or at `-scope`, which
  the file then sees as the top. Several files add to the same intent.
- `upf_eval script` runs UPF commands and returns the last one's result. It
  runs in the scope the previous `upf_eval` left.

Each is one undo step, and all or nothing. Errors and warnings:
[`MESSAGES.md`](MESSAGES.md). Read the netlist first (`read_verilog
-netlist`, `link`, `current_schematic`): names are looked up as the file is
read, and one that isn't in the design is an error.

UPF runs in a Tcl interpreter of its own: `set`, `if`, `foreach`, `proc` and
`source` work, and neither its commands nor its variables touch the
session's. The variables stay for the next read.

To read a changed file again, delete the intent first:

```tcl
delete_upf_power_intent upf_power_intent:upf
upf_read top.upf
```

## UPF commands that are read

Option names must be written in full. An option in *italics* is accepted with
a warning and has no effect. The objects are in [`OBJECTS.md`](OBJECTS.md).

| Command | Options |
|---|---|
| `add_port_state supply` | `-state` |
| `add_power_state object` | `-supply`, `-domain`, `-group`, `-model`, `-instance`, `-update`, `-state` with `-supply_expr`, `-logic_expr`, `-simstate`, `-legal`, `-illegal`, `-update`, *`-complete`*, *`-power_expr`* |
| `add_pst_state state` | `-pst`, `-state` |
| `add_supply_state supply` | `-state` |
| `associate_supply_set supply_set` | `-handle` |
| `connect_logic_net net` | `-ports`, *`-reconnect`* |
| `connect_supply_net net` | `-ports`, `-pins`, `-pg_type`, `-cells`, `-domain`, `-rail_connection`, *`-vct`* |
| `connect_supply_set supply_set` | `-connect`, `-elements`, `-exclude_elements`, *`-transitive`* |
| `create_logic_net name` |  |
| `create_logic_port name` | `-direction` |
| `create_power_domain name` | `-elements`, `-exclude_elements`, `-include_scope`, `-scope`, `-supply`, `-available_supplies`, `-atomic`, `-update`, *`-subdomains`*, *`-define_func_type`*, *`-simulation_only`* |
| `create_power_switch name` | `-output_supply_port`, `-input_supply_port`, `-control_port`, `-on_state`, `-off_state`, `-on_partial_state`, `-error_state`, `-ack_port`, `-ack_delay`, `-supply_set`, `-domain`, `-instances`, *`-switch_type`* |
| `create_pst name` | `-supplies` |
| `create_supply_net name` | `-domain`, `-reuse`, `-resolve` |
| `create_supply_port name` | `-domain`, `-direction` |
| `create_supply_set name` | `-function`, `-reference_gnd`, `-update` |
| `find_objects scope` | `-pattern`, `-object_type`, `-direction`, `-transitive`, `-regexp`, `-exact`, `-ignore_case`, `-non_leaf`, `-leaf_only`, *`-traverse_macros`* |
| `load_upf file` | `-scope`, *`-version`*, *`-hide_globals`*, *`-params`* |
| `load_upf_protected file` | `-scope`, *`-version`*, *`-hide_globals`*, *`-params`* |
| `map_isolation_cell strategies` | `-domain`, `-lib_cells`, `-elements`, `-port_map`, *`-exclude_elements`*, *`-lib_cell_type`*, *`-lib_model_name`*, *`-port`* |
| `map_level_shifter_cell strategies` | `-domain`, `-lib_cells`, `-elements`, `-port_map`, *`-exclude_elements`*, *`-lib_cell_type`*, *`-lib_model_name`*, *`-port`* |
| `map_power_switch strategies` | `-domain`, `-lib_cells`, `-elements`, `-port_map`, *`-exclude_elements`*, *`-lib_cell_type`*, *`-lib_model_name`*, *`-port`* |
| `map_retention_cell strategies` | `-domain`, `-lib_cells`, `-elements`, `-port_map`, *`-exclude_elements`*, *`-lib_cell_type`*, *`-lib_model_name`*, *`-port`* |
| `set_design_attributes` | `-elements`, `-models`, `-attribute`, `-is_leaf_cell`, `-is_macro_cell`, *`-is_hard_macro`*, *`-is_soft_macro`*, *`-is_refinable_macro`*, *`-exclude_elements`*, *`-switch_type`* |
| `set_design_top root` |  |
| `set_domain_supply_net domain` | `-primary_power_net`, `-primary_ground_net` |
| `set_isolation strategy` | `-domain`, `-elements`, `-exclude_elements`, `-instance`, `-update`, `-applies_to`, `-source`, `-sink`, `-location`, `-name_prefix`, `-name_suffix`, `-no_isolation`, `-force_isolation`, `-diff_supply_only`, `-clamp_value`, `-isolation_signal`, `-isolation_sense`, `-isolation_supply`, `-isolation_supply_set`, `-isolation_power_net`, `-isolation_ground_net`, *`-transitive`*, *`-applies_to_boundary`*, *`-use_equivalence`*, *`-use_functional_equivalence`*, *`-applies_to_clamp`*, *`-applies_to_sink_off_clamp`*, *`-applies_to_source_off_clamp`*, *`-sink_off_clamp`*, *`-source_off_clamp`*, *`-async_set_reset`*, *`-async_clamp_value`* |
| `set_isolation_control strategy` | `-domain`, `-isolation_signal`, `-isolation_sense`, `-location` |
| `set_level_shifter strategy` | `-domain`, `-elements`, `-exclude_elements`, `-instance`, `-update`, `-applies_to`, `-source`, `-sink`, `-location`, `-name_prefix`, `-name_suffix`, `-no_shift`, `-force_shift`, `-rule`, `-threshold`, `-input_supply`, `-output_supply`, `-internal_supply`, `-input_supply_set`, `-output_supply_set`, `-internal_supply_set`, *`-transitive`*, *`-applies_to_boundary`*, *`-use_equivalence`*, *`-use_functional_equivalence`* |
| `set_port_attributes` | `-model`, `-elements`, `-exclude_elements`, `-ports`, `-exclude_ports`, `-applies_to`, `-attribute`, `-driver_supply`, `-driver_supply_set`, `-receiver_supply`, `-receiver_supply_set`, `-repeater_supply`, `-repeater_supply_set`, `-related_power_port`, `-related_ground_port`, `-related_bias_ports`, `-pg_type`, `-clamp_value`, `-feedthrough`, `-unconnected`, `-is_isolated`, `-is_analog`, *`-literal_supply`*, *`-sink_off_clamp`*, *`-source_off_clamp`*, *`-transitive`* |
| `set_retention strategy` | `-domain`, `-elements`, `-exclude_elements`, `-instance`, `-update`, `-retention_supply`, `-retention_supply_set`, `-retention_power_net`, `-retention_ground_net`, `-no_retention`, `-save_signal`, `-restore_signal`, `-save_condition`, `-restore_condition`, `-retention_condition`, `-use_retention_as_primary`, *`-transitive`*, *`-applies_to`*, *`-parameters`* |
| `set_retention_control strategy` | `-domain`, `-save_signal`, `-restore_signal`, *`-assert_r_mutex`*, *`-assert_s_mutex`*, *`-assert_rs_mutex`* |
| `set_scope [instance]` |  |
| `set_variation` | `-supply`, `-range` |
| `upf_version [version]` |  |
| `use_interface_cell name` | `-domain`, `-lib_cells`, `-elements`, `-port_map`, `-strategy`, *`-exclude_elements`*, *`-lib_cell_type`*, *`-lib_model_name`*, *`-port`*, *`-map`*, *`-applies_to_clamp`*, *`-force_function`*, *`-inverter_supply_set`* |

What to know about some of them:

- **Names** are relative to the current scope, or to the top with a leading
  `/`. In a file loaded with `-scope`, the top is that scope. A bus name means
  its bits, and `d[3:0]` those bits.
- **`load_upf`** looks for a relative file name in the working directory, then
  beside the file that loads it. The scope is put back afterwards.
- **`create_power_domain`** without `-elements` holds the whole current scope.
  Every domain has a `primary` supply set, given or not.
- **`-update`** adds to the lists a domain or strategy has, and replaces its
  other values.
- **`set_isolation` and `set_level_shifter`** without `-applies_to` leave
  `applies_to` empty.
- **`add_power_state`** takes both `-state {NAME -supply_expr {...}}` and
  `-state NAME {-supply_expr {...}}`. Supply expressions of comparisons joined
  by `&&` become `upf_state_term` objects, with voltages as nominal, `min max`
  or `min nominal max`. Conditions on signals stay as text.
- **`set_variation`** keeps `-range` as it is written.
- **Power models** (`begin_power_model` to `end_power_model`) describe library
  cells, not the design: their commands are only kept.

## Other commands

The standard's other commands (`bind_checker`, `add_state_transition`,
`define_isolation_cell`, `apply_power_model`, `query_*`, `save_upf` and so on)
have no effect. They don't stop the file: they are kept in order as
`upf_command` objects, with one warning for each command name in a read
(`UPF-007`). A command that is neither the standard's nor Tcl's, such as a
misspelt one, is an error (`UPF-006`).
