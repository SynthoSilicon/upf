# upf database objects

What a UPF file says, as Layout Engine database objects: `get_upf_<type>s`
(name patterns, `-of`, `-filter`), `get_properties` and `report_properties`
work on every one. They are saved in `.led` files and can be undone.

- **Only UPF commands make or change them** (`read_upf`, `upf_eval`:
  [`COMMANDS.md`](COMMANDS.md)): there are no `create_upf_` or `update_upf_`
  commands. `delete_upf_power_intent upf_power_intent:upf` deletes everything;
  parts can't be deleted.
- **One power intent**, `upf_power_intent:upf`, for one design.
- **Full names:** a `name` is a path from the top design, whatever scope the
  command ran in. Net `VDD` made in scope `u_core` is `u_core/VDD`; supply set
  `SS`'s ground is `SS.ground`; domain `PD`'s own primary supply set is
  `PD.primary`, and its isolation strategy `iso` is `PD.iso`.
- **Supplies by name:** where a supply can be of several classes, the field
  holds its full name. `upf::find_supply` (`upf/intent.hpp`) finds the object;
  `upf::resolve_function` follows a supply set's function to its net.
- **Design objects "in place"** (instances, pins, ports, nets) are references
  into the hierarchy: `u_a/u_x` and `u_b/u_x` are different even when `u_a`
  and `u_b` are the same design. They follow renames. One whose object is
  deleted reads as nothing from Tcl; in C++, check that `Root` still has it.
  The lists of names beside them (`elements`) stay as the file gave them.
- **What the file didn't say** is empty; nothing is worked out from other
  commands. Which supply a cell really has, and at what voltage, is up to what
  reads the intent.

Every object but the `UpfPowerIntent` also has `source` (`file:line` of its
command; see below), `sequence` (the command's place in the order they ran; objects of
one command share it) and `scope` (where the command ran).

A later command that changes an object, such as `add_power_state -update` or
`set_isolation -update`, adds its own line to `source`: `top.upf:3, top.upf:9`.
A command inside a proc, or in a file that a proc loads, also has the line outside any proc that called it:
`procs.upf:4 (from top.upf:12)`. Commands typed at the prompt have no line.

### `UpfPowerIntent`

The design's power intent: one object, upf_power_intent:upf, made by the first UPF command. Token `upf_power_intent:NAME`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Always upf: there is one |
| `design` | Design | The top design it is for |
| `version` | str | The UPF version the files declare (upf_version) |
| `files` | list of str | The files read, in order |
| `current_scope` | str | The scope the next command runs in, as a path from the top design (set_scope) |
| `root_scope` | str | The scope that / means: the top design, or the one a file is being loaded into |
| `power_model` | str | The power model whose commands are being read; they aren't about this design |
| `last_sequence` | int | How many commands have run |
| `domains` | list of UpfPowerDomain | Its domains |
| `supply_ports` | list of UpfSupplyPort | Its supply ports |
| `supply_nets` | list of UpfSupplyNet | Its supply nets |
| `connections` | list of UpfSupplyConnection | Its connections |
| `power_switches` | list of UpfPowerSwitch | Its power switches |
| `supply_states` | list of UpfSupplyState | Its supply states |
| `power_states` | list of UpfPowerState | Its power states |
| `psts` | list of UpfPst | Its psts |
| `variations` | list of UpfVariation | Its variations |
| `cell_mappings` | list of UpfCellMapping | Its cell mappings |
| `port_attributes` | list of UpfPortAttribute | Its port attributes |
| `design_attributes` | list of UpfDesignAttribute | Its design attributes |
| `logic_nets` | list of UpfLogicNet | Its logic nets |
| `logic_ports` | list of UpfLogicPort | Its logic ports |
| `commands` | list of UpfCommand | Its commands |
| `supply_sets` | list of UpfSupplySet | Its supply sets that aren't a domain's own |

### `UpfPowerDomain`

Instances that share their primary supply (create_power_domain). Token `upf_power_domain:NAME`. In `UpfPowerIntent.domains`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name |
| `includes_top` | bool | It holds the top design itself, and so every instance no other domain takes |
| `elements` | list of str | The objects in it, with everything below them that no other domain takes, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances in it, with everything below them that no other domain takes |
| `pins` | list of Pin in place | The instance pins in it, with everything below them that no other domain takes |
| `ports` | list of Port in place | The ports in it, with everything below them that no other domain takes |
| `excluded_elements` | list of str | The objects left out of it, by full name; empty for the top design itself |
| `excluded_cells` | list of Instance in place | The instances left out of it |
| `excluded_pins` | list of Pin in place | The instance pins left out of it |
| `excluded_ports` | list of Port in place | The ports left out of it |
| `atomic` | bool | It can't be split into smaller domains |
| `available_supplies` | list of str | Other supplies its cells may use |
| `supply_sets` | list of UpfSupplySet | Its supply sets: primary and any others |
| `isolations` | list of UpfIsolation | Its isolation strategies |
| `level_shifters` | list of UpfLevelShifter | Its level shifter strategies |
| `retentions` | list of UpfRetention | Its retention strategies |

### `UpfIsolation`

Isolation of a domain's boundary ports (set_isolation). Token `upf_isolation:NAME`. In `UpfPowerDomain.isolations`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name: DOMAIN.iso |
| `strategy` | str | Its name within its domain |
| `whole_domain` | bool | No elements were named: it applies to the whole domain |
| `elements` | list of str | The objects it applies to, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances it applies to |
| `pins` | list of Pin in place | The instance pins it applies to |
| `ports` | list of Port in place | The ports it applies to |
| `excluded_elements` | list of str | The objects it leaves out, by full name; empty for the top design itself |
| `excluded_cells` | list of Instance in place | The instances it leaves out |
| `excluded_pins` | list of Pin in place | The instance pins it leaves out |
| `excluded_ports` | list of Port in place | The ports it leaves out |
| `applies_to` | UpfBoundary | Which of the domain's boundary ports it applies to, when the command says |
| `source_supply` | str | Only ports driven by this supply set or domain (-source) |
| `sink_supply` | str | Only ports received by this supply set or domain (-sink) |
| `location` | str | Where the cells go: self, parent, other, fanout, automatic and so on |
| `instances` | list of Instance in place | Cells already in the design that implement it |
| `name_prefix` | str | Prefix of the names of inserted cells |
| `name_suffix` | str | Suffix of the names of inserted cells |
| `no_isolation` | bool | Its ports must not be isolated |
| `force_isolation` | bool | Its ports are isolated even where it isn't needed |
| `diff_supply_only` | bool | Only ports whose driver and receiver have different supplies |
| `clamp_values` | list of str | The values its outputs are held at: 0, 1, Z, latch, any or a value; one, or one per signal |
| `isolation_supplies` | list of str | The supplies of its cells; one, or one per signal |
| `power_net` | str | Its cells' power net (-isolation_power_net) |
| `ground_net` | str | Its cells' ground net (-isolation_ground_net) |
| `controls` | list of UpfControlSignal | Its isolation signals |

### `UpfLevelShifter`

Level shifting of a domain's boundary ports (set_level_shifter). Token `upf_level_shifter:NAME`. In `UpfPowerDomain.level_shifters`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name: DOMAIN.ls |
| `strategy` | str | Its name within its domain |
| `whole_domain` | bool | No elements were named: it applies to the whole domain |
| `elements` | list of str | The objects it applies to, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances it applies to |
| `pins` | list of Pin in place | The instance pins it applies to |
| `ports` | list of Port in place | The ports it applies to |
| `excluded_elements` | list of str | The objects it leaves out, by full name; empty for the top design itself |
| `excluded_cells` | list of Instance in place | The instances it leaves out |
| `excluded_pins` | list of Pin in place | The instance pins it leaves out |
| `excluded_ports` | list of Port in place | The ports it leaves out |
| `applies_to` | UpfBoundary | Which of the domain's boundary ports it applies to, when the command says |
| `source_supply` | str | Only ports driven by this supply set or domain (-source) |
| `sink_supply` | str | Only ports received by this supply set or domain (-sink) |
| `location` | str | Where the cells go: self, parent, other, fanout, automatic and so on |
| `instances` | list of Instance in place | Cells already in the design that implement it |
| `name_prefix` | str | Prefix of the names of inserted cells |
| `name_suffix` | str | Suffix of the names of inserted cells |
| `no_shift` | bool | Its ports must not be level shifted |
| `force_shift` | bool | Its ports are level shifted even where it isn't needed |
| `rule` | UpfShiftRule | The voltage differences it is for |
| `threshold` | voltage | The smallest voltage difference that needs a level shifter |
| `input_supply` | str | The supply of its cells' input side |
| `output_supply` | str | The supply of its cells' output side |
| `internal_supply` | str | The supply of its cells' internal circuits |

### `UpfRetention`

Registers of a domain that keep their state while it is off (set_retention). Token `upf_retention:NAME`. In `UpfPowerDomain.retentions`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name: DOMAIN.ret |
| `strategy` | str | Its name within its domain |
| `whole_domain` | bool | No elements were named: it applies to the whole domain |
| `elements` | list of str | The objects it applies to, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances it applies to |
| `pins` | list of Pin in place | The instance pins it applies to |
| `ports` | list of Port in place | The ports it applies to |
| `excluded_elements` | list of str | The objects it leaves out, by full name; empty for the top design itself |
| `excluded_cells` | list of Instance in place | The instances it leaves out |
| `excluded_pins` | list of Pin in place | The instance pins it leaves out |
| `excluded_ports` | list of Port in place | The ports it leaves out |
| `no_retention` | bool | Its registers must not be retained |
| `retention_supply` | str | The supply that keeps the state |
| `power_net` | str | The power net that keeps the state (-retention_power_net) |
| `ground_net` | str | The ground net that keeps the state (-retention_ground_net) |
| `save_condition` | str | Condition for saving |
| `restore_condition` | str | Condition for restoring |
| `retention_condition` | str | Condition for keeping the state |
| `use_retention_as_primary` | bool | The registers' outputs are driven from the retention supply |
| `instances` | list of Instance in place | Cells already in the design that implement it |
| `controls` | list of UpfControlSignal | Its save and restore signals |

### `UpfControlSignal`

A logic signal that controls a strategy or a power switch. Token `upf_control_signal:N`. In `UpfIsolation.controls` or `UpfRetention.controls` or `UpfPowerSwitch.controls`.

| Field | Type | What it is |
|---|---|---|
| `role` | UpfControlRole | What it does |
| `control_port` | str | The power switch's port it connects to |
| `signal` | str | The signal, by full name: a net, pin or port of the design, or a UPF logic net or port |
| `sense` | UpfSense | When it is active |
| `expression` | str | What a power switch drives an acknowledge signal with |
| `delay` | time | How long after switching an acknowledge signal changes |
| `net` | Net in place | The signal, if it's a net of the design |
| `pin` | Pin in place | The signal, if it's an instance's pin |
| `port` | Port in place | The signal, if it's a port of the design |

### `UpfSupplyPort`

A supply port of a scope or of a power switch (create_supply_port). Token `upf_supply_port:NAME`. In `UpfPowerIntent.supply_ports`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name; a power switch's is SWITCH/PORT |
| `direction` | UpfDirection | Its direction |
| `domain` | UpfPowerDomain | The domain it was made for |
| `power_switch` | UpfPowerSwitch | The power switch it's a port of |

### `UpfSupplyNet`

A supply net (create_supply_net). Token `upf_supply_net:NAME`. In `UpfPowerIntent.supply_nets`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name |
| `domains` | list of UpfPowerDomain | The domains it was made for or is reused in |
| `resolution` | str | How several drivers combine: unresolved, one_hot, parallel, parallel_one_hot or a function |

### `UpfSupplySet`

Supplies that belong together, one per function (create_supply_set). Token `upf_supply_set:NAME`. In `UpfPowerIntent.supply_sets` or `UpfPowerDomain.supply_sets`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name; a domain's own is DOMAIN.HANDLE |
| `handle` | str | Its name within its domain; empty for one that isn't a domain's own |
| `same_as` | UpfSupplySet | The supply set a domain's own one stands for (associate_supply_set) |
| `reference_ground` | str | The net its voltages are measured from |
| `functions` | list of UpfSupplyFunction | Its supplies by function |

### `UpfSupplyFunction`

One supply of a supply set: power, ground or a bias. Token `upf_supply_function:NAME`. In `UpfSupplySet.functions`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name: SUPPLY_SET.FUNCTION |
| `function` | str | power, ground, nwell, pwell, deepnwell, deeppwell or the file's own |
| `net` | UpfSupplyNet | The supply net it is |
| `same_as` | UpfSupplyFunction | The other supply set's function it is |

### `UpfSupplyConnection`

A supply connected to supply ports and power pins (connect_supply_net, connect_supply_set). Token `upf_supply_connection:N`. In `UpfPowerIntent.connections`.

| Field | Type | What it is |
|---|---|---|
| `supply` | str | What is connected: a supply net or port, or a supply set's function, by full name |
| `net` | UpfSupplyNet | The supply, if it's a supply net |
| `function` | UpfSupplyFunction | The supply, if it's a supply set's function |
| `port` | UpfSupplyPort | The supply, if it's a supply port |
| `to_ports` | list of UpfSupplyPort | The supply ports it connects to |
| `design_ports` | list of Port in place | The design's own ports it connects to |
| `pin_cells` | list of Instance in place | The instances of the power pins it connects to, one per pin_names entry |
| `pin_names` | list of str | The names of those power pins on their instances |
| `pg_types` | list of str | It connects to the power pins of these types, of the domain or cells below |
| `domain` | UpfPowerDomain | The domain whose cells' power pins it connects to |
| `cells` | list of Instance in place | The instances, with all below them, whose power pins it connects to |
| `excluded_cells` | list of Instance in place | Instances left out |
| `whole_scope` | bool | It connects to the power pins of every instance in its scope |
| `rail` | str | The kind of rail it connects to (-rail_connection) |

### `UpfPowerSwitch`

A power switch (create_power_switch). Token `upf_power_switch:NAME`. In `UpfPowerIntent.power_switches`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name |
| `domain` | UpfPowerDomain | The domain it is in |
| `input_ports` | list of UpfSupplyPort | Its supply inputs |
| `output_port` | UpfSupplyPort | Its supply output |
| `supply_set` | str | The supply set of its control circuits |
| `instances` | list of Instance in place | Cells already in the design that implement it |
| `states` | list of UpfSwitchState | Its states |
| `controls` | list of UpfControlSignal | Its control and acknowledge signals |

### `UpfSwitchState`

A state of a power switch. Token `upf_switch_state:N`. In `UpfPowerSwitch.states`.

| Field | Type | What it is |
|---|---|---|
| `state` | str | Its name |
| `kind` | UpfSwitchStateKind | What the switch does in it |
| `input_port` | UpfSupplyPort | The input connected to the output in it |
| `expression` | str | Its condition on the switch's control ports |

### `UpfSupplyState`

A named voltage of a supply, or off (add_port_state, add_supply_state). Token `upf_supply_state:N`. In `UpfPowerIntent.supply_states`.

| Field | Type | What it is |
|---|---|---|
| `state` | str | Its name |
| `supply` | str | Whose state it is: a supply net or port, or a supply set's function, by full name |
| `net` | UpfSupplyNet | The supply, if it's a supply net |
| `function` | UpfSupplyFunction | The supply, if it's a supply set's function |
| `port` | UpfSupplyPort | The supply, if it's a supply port |
| `is_off` | bool | The supply is off in it |
| `voltage` | voltage | Its nominal voltage |
| `voltage_min` | voltage | Its lowest voltage |
| `voltage_max` | voltage | Its highest voltage |

### `UpfPowerState`

A state of a supply set, a domain or another object (add_power_state). Token `upf_power_state:NAME`. In `UpfPowerIntent.power_states`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name: OBJECT.STATE |
| `state` | str | Its name |
| `object_name` | str | Whose state it is, by full name |
| `supply_set` | UpfSupplySet | The supply set whose state it is |
| `domain` | UpfPowerDomain | The domain whose state it is |
| `supply_expression` | str | Its condition on supplies |
| `logic_expression` | str | Its condition on signals and other states |
| `simstate` | str | How simulation treats it |
| `illegal` | bool | The design must not be in it |
| `terms` | list of UpfStateTerm | The supplies and other states its expressions name |

### `UpfStateTerm`

What a power state says of one supply or of another object's state. Token `upf_state_term:N`. In `UpfPowerState.terms`.

| Field | Type | What it is |
|---|---|---|
| `object_name` | str | The supply or object, by full name |
| `negated` | bool | It must not be so (!=) |
| `is_supply` | bool | It's about a supply: its status and voltage |
| `status` | UpfSupplyStatus | Whether the supply is on |
| `voltage` | voltage | Its nominal voltage |
| `voltage_min` | voltage | Its lowest voltage |
| `voltage_max` | voltage | Its highest voltage |
| `state` | str | The other object's state |
| `function` | UpfSupplyFunction | The supply, if it's a supply set's function |
| `net` | UpfSupplyNet | The supply, if it's a supply net |
| `port` | UpfSupplyPort | The supply, if it's a supply port |
| `supply_set` | UpfSupplySet | The other object, if it's a supply set |
| `domain` | UpfPowerDomain | The other object, if it's a domain |

### `UpfPst`

A power state table (create_pst). Token `upf_pst:NAME`. In `UpfPowerIntent.psts`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name |
| `supplies` | list of str | Its columns: supply ports, nets and functions, by full name |
| `states` | list of UpfPstState | Its rows |

### `UpfPstState`

A row of a power state table (add_pst_state). Token `upf_pst_state:NAME`. In `UpfPst.states`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name: TABLE.STATE |
| `state` | str | Its name |
| `supply_states` | list of str | Each supply's state, in the table's order; * for any |

### `UpfVariation`

How far supplies vary from their voltage (set_variation). Token `upf_variation:N`. In `UpfPowerIntent.variations`.

| Field | Type | What it is |
|---|---|---|
| `supplies` | list of str | The supplies, by full name |
| `range` | list of double | The range as the command gave it, lowest first |

### `UpfCellMapping`

Library cells that implement strategies or switches (map_ commands, use_interface_cell). Token `upf_cell_mapping:N`. In `UpfPowerIntent.cell_mappings`.

| Field | Type | What it is |
|---|---|---|
| `kind` | UpfMappingKind | What it is for |
| `strategies` | list of str | The strategies or power switches, by full name |
| `domain` | UpfPowerDomain | Their domain |
| `lib_cells` | list of str | The library cells to use |
| `elements` | list of str | The objects it is limited to, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances it is limited to |
| `pins` | list of Pin in place | The instance pins it is limited to |
| `ports` | list of Port in place | The ports it is limited to |
| `port_map` | list of str | The cells' ports and what they connect to, as the command gave them |

### `UpfPortAttribute`

Supplies and attributes of ports (set_port_attributes). Token `upf_port_attribute:N`. In `UpfPowerIntent.port_attributes`.

| Field | Type | What it is |
|---|---|---|
| `elements` | list of str | The objects it applies to, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances it applies to |
| `pins` | list of Pin in place | The instance pins it applies to |
| `ports` | list of Port in place | The ports it applies to |
| `excluded_elements` | list of str | The objects it leaves out, by full name; empty for the top design itself |
| `excluded_cells` | list of Instance in place | The instances it leaves out |
| `excluded_pins` | list of Pin in place | The instance pins it leaves out |
| `excluded_ports` | list of Port in place | The ports it leaves out |
| `applies_to` | UpfBoundary | Which ports of the instances it applies to, when the command says |
| `driver_supply` | str | The supply of what drives the ports from outside |
| `receiver_supply` | str | The supply of what receives the ports outside |
| `repeater_supply` | str | The supply of repeaters on the ports |
| `related_power_port` | str | The ports' power port |
| `related_ground_port` | str | The ports' ground port |
| `related_bias_ports` | list of str | The ports' bias ports |
| `pg_type` | str | The ports' power pin type |
| `clamp_value` | str | The value the ports must be isolated to |
| `feedthrough` | bool | The ports are connected to each other inside |
| `unconnected` | bool | The ports aren't connected inside |
| `is_isolated` | bool | The ports are isolated inside |
| `is_analog` | bool | The ports are analog |
| `attribute_names` | list of str | Names of the attributes it sets |
| `attribute_values` | list of str | Their values, in the same order |

### `UpfDesignAttribute`

Attributes of instances or models (set_design_attributes). Token `upf_design_attribute:N`. In `UpfPowerIntent.design_attributes`.

| Field | Type | What it is |
|---|---|---|
| `elements` | list of str | The objects it applies to, by full name; empty for the top design itself |
| `cells` | list of Instance in place | The instances it applies to |
| `pins` | list of Pin in place | The instance pins it applies to |
| `ports` | list of Port in place | The ports it applies to |
| `models` | list of str | The models it applies to |
| `is_leaf_cell` | bool | They are treated as leaf cells |
| `is_macro_cell` | bool | They are macros |
| `attribute_names` | list of str | Names of the attributes it sets |
| `attribute_values` | list of str | Their values, in the same order |

### `UpfLogicNet`

A control net made in UPF (create_logic_net). Token `upf_logic_net:NAME`. In `UpfPowerIntent.logic_nets`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name |
| `connected_to` | list of str | What connect_logic_net connects it to, by full name: nets, pins and ports of the design, or UPF logic ports |
| `nets` | list of Net in place | The nets of the design it connects to |
| `pins` | list of Pin in place | The instance pins it connects to |
| `ports` | list of Port in place | The ports of the design it connects to |

### `UpfLogicPort`

A control port made in UPF (create_logic_port). Token `upf_logic_port:NAME`. In `UpfPowerIntent.logic_ports`.

| Field | Type | What it is |
|---|---|---|
| `name` | str | Its full name |
| `direction` | UpfDirection | Its direction |

### `UpfCommand`

A UPF command that was read but has no effect here. Token `upf_command:N`. In `UpfPowerIntent.commands`.

| Field | Type | What it is |
|---|---|---|
| `command` | str | Its name |
| `text` | str | The whole command, after Tcl substitution |

### Enums

| Enum | Values |
|---|---|
| `UpfDirection` | `IN` into its scope; `OUT` out of its scope; `INOUT` both |
| `UpfBoundary` | `BOTH` inputs and outputs; `INPUTS` inputs; `OUTPUTS` outputs |
| `UpfShiftRule` | `BOTH` either way; `LOW_TO_HIGH` from a lower to a higher voltage; `HIGH_TO_LOW` from a higher to a lower voltage |
| `UpfSense` | `HIGH` while it is high; `LOW` while it is low; `POSEDGE` when it rises; `NEGEDGE` when it falls |
| `UpfControlRole` | `ISOLATE` turns isolation on; `SAVE` saves the registers' state; `RESTORE` restores the registers' state; `SWITCH` controls a power switch; `ACKNOWLEDGE` is driven by a power switch once it has switched |
| `UpfSupplyStatus` | `UNDETERMINED` not known; `OFF` off; `PARTIAL_ON` on, but not fully; `FULL_ON` on |
| `UpfSwitchStateKind` | `ON` connects its input to its output; `PARTIAL_ON` connects them partly; `OFF` disconnects them; `ERROR` is not allowed |
| `UpfMappingKind` | `ANY` isolation and level shifters together; `ISOLATION` isolation; `LEVEL_SHIFTER` level shifters; `RETENTION` retention; `POWER_SWITCH` power switches |
