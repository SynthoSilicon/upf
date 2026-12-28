"""upf's database classes, merged into Layout Engine's schema at build time.

docs/OBJECTS.md documents every class.

Every class is what a UPF file says: saved in .led files, undoable, and made
and changed only by UPF commands (read_upf, upf_eval), so Tcl has no
create_ or update_ command for them. Only the whole UpfPowerIntent can be
deleted. Names are therefore fixed, and a field may name another object by
its full name (`supply`) where it can be of several classes.

Full names are paths from the top design: supply net VDD made in scope u_core
is `u_core/VDD`, supply set SS's ground is `SS.ground`, and domain PD's
isolation strategy iso is `PD.iso`.

Until upf's first release (its first v* tag) the snapshot of VERSION is
re-recorded when a class changes, instead of bumping it.
"""

from codegen.schema import Field, Klass

VERSION = "0.1.0"

# The power intent's child classes: (class name, list name).
_CHILDREN = []


def _f(name, type, example, description, **extra):
    return Field(name=name, description=description, type=type, example=example, **extra)


def _enum(name, description, values):
    """An enum: the first value is the default of a field left unset."""
    return Klass(
        name=name,
        description=description,
        is_enum=True,
        has_pool=False,
        fields=[Field(name=value, description=text, type="int", value=i) for i, (value, text) in enumerate(values)],
    )


def _origin():
    return [
        _f("source", "str", "top.upf:12", "file:line of the UPF command that made it and of each later one that changed it, with the line that called the proc a command is in"),
        _f("sequence", "int", 7, "Its command's place in the order the commands ran"),
        _f("scope", "str", "u_core", "The scope its command ran in, as a path from the top design; empty for the top"),
    ]


def _name(example, description):
    return _f("name", "str", example, description, index=True)


def _class(name, description, fields, parents=None, children=(), **options):
    """A class of the power intent. `parents` are (field, class, list) triples;
    without any it's a child of the UpfPowerIntent, in the list `options` names."""
    list_name = options.pop("list_name", None)
    if parents is None:
        parents = [("intent", "UpfPowerIntent", list_name)]
        _CHILDREN.append((name, list_name))
    return Klass(
        name=name,
        description=description,
        tcl_create=False,
        tcl_update=False,
        tcl_delete=False,
        fields=[Field(name=field, description=f"The {_words(type)} it belongs to", type=type, parent=list_name)
                for field, type, list_name in parents]
        + fields
        + _origin()
        + [Field(name=child_list, description=text, type=type, is_list=True, is_child=True) for child_list, type, text in children],
        **options,
    )


def _words(class_name):
    return "".join(" " + c.lower() if c.isupper() else c for c in class_name.removeprefix("Upf")).strip()


def _ref(name, type, description, **extra):
    return Field(name=name, description=description, type=type, is_optional=not extra.get("is_list", False), **extra)


def _supply(what):
    """A supply of any kind: its full name, and the object it is."""
    return [
        _f("supply", "str", "u_core/VDD", f"{what}: a supply net or port, or a supply set's function, by full name"),
        _ref("net", "UpfSupplyNet", "The supply, if it's a supply net"),
        _ref("function", "UpfSupplyFunction", "The supply, if it's a supply set's function"),
        _ref("port", "UpfSupplyPort", "The supply, if it's a supply port"),
    ]


def _elements(prefix="", what="it applies to"):
    """Design objects of several kinds: one list per kind, and the names as given."""
    return [
        _f(f"{prefix}elements", "str", "u_core", f"The objects {what}, by full name; empty for the top design itself", is_list=True),
        _ref(f"{prefix}cells", "Instance", f"The instances {what}", is_list=True, occurrence=True),
        _ref(f"{prefix}pins", "Pin", f"The instance pins {what}", is_list=True, occurrence=True),
        _ref(f"{prefix}ports", "Port", f"The ports {what}", is_list=True, occurrence=True),
    ]


def _attributes():
    return [
        _f("attribute_names", "str", "vendor_note", "Names of the attributes it sets", is_list=True),
        _f("attribute_values", "str", "keep", "Their values, in the same order", is_list=True),
    ]


def _volts():
    return [
        _f("voltage", "voltage", 0.9, "Its nominal voltage", is_optional=True),
        _f("voltage_min", "voltage", 0.81, "Its lowest voltage", is_optional=True),
        _f("voltage_max", "voltage", 0.99, "Its highest voltage", is_optional=True),
    ]


def _strategy(kind):
    """What isolation, level shifter and retention strategies share."""
    return [
        _name("u_core/PD.keep", f"Its full name: DOMAIN.{kind}"),
        _f("strategy", "str", "keep", "Its name within its domain"),
        _f("whole_domain", "bool", True, "No elements were named: it applies to the whole domain"),
        *_elements(),
        *_elements("excluded_", "it leaves out"),
    ]


def _placement():
    return [
        _f("applies_to", "UpfBoundary", "INPUTS", "Which of the domain's boundary ports it applies to, when the command says", is_optional=True),
        _f("source_supply", "str", "SS_A", "Only ports driven by this supply set or domain (-source)"),
        _f("sink_supply", "str", "SS_B", "Only ports received by this supply set or domain (-sink)"),
        _f("location", "str", "parent", "Where the cells go: self, parent, other, fanout, automatic and so on"),
        _ref("instances", "Instance", "Cells already in the design that implement it", is_list=True, occurrence=True),
        _f("name_prefix", "str", "iso_", "Prefix of the names of inserted cells"),
        _f("name_suffix", "str", "_iso", "Suffix of the names of inserted cells"),
    ]


def _enums():
    return [
        _enum("UpfDirection", "A supply or logic port's direction", [("IN", "Into its scope"), ("OUT", "Out of its scope"), ("INOUT", "Both")]),
        _enum("UpfBoundary", "Ports of a domain's boundary", [("BOTH", "Inputs and outputs"), ("INPUTS", "Inputs"), ("OUTPUTS", "Outputs")]),
        _enum("UpfShiftRule", "Voltage differences that need a level shifter", [
            ("BOTH", "Either way"), ("LOW_TO_HIGH", "From a lower to a higher voltage"), ("HIGH_TO_LOW", "From a higher to a lower voltage")]),
        _enum("UpfSense", "When a control signal is active", [
            ("HIGH", "While it is high"), ("LOW", "While it is low"), ("POSEDGE", "When it rises"), ("NEGEDGE", "When it falls")]),
        _enum("UpfControlRole", "What a control signal does", [
            ("ISOLATE", "Turns isolation on"), ("SAVE", "Saves the registers' state"), ("RESTORE", "Restores the registers' state"),
            ("SWITCH", "Controls a power switch"), ("ACKNOWLEDGE", "Is driven by a power switch once it has switched")]),
        _enum("UpfSupplyStatus", "Whether a supply is on", [
            ("UNDETERMINED", "Not known"), ("OFF", "Off"), ("PARTIAL_ON", "On, but not fully"), ("FULL_ON", "On")]),
        _enum("UpfSwitchStateKind", "What a power switch does in a state", [
            ("ON", "Connects its input to its output"), ("PARTIAL_ON", "Connects them partly"), ("OFF", "Disconnects them"),
            ("ERROR", "Is not allowed")]),
        _enum("UpfMappingKind", "The strategies a cell mapping is for", [
            ("ANY", "Isolation and level shifters together"), ("ISOLATION", "Isolation"), ("LEVEL_SHIFTER", "Level shifters"),
            ("RETENTION", "Retention"), ("POWER_SWITCH", "Power switches")]),
    ]


def _domain_classes():
    return [
        _class(
            "UpfPowerDomain", "Instances that share their primary supply (create_power_domain)",
            [
                _name("u_core/PD", "Its full name"),
                _f("includes_top", "bool", True, "It holds the top design itself, and so every instance no other domain takes"),
                *_elements("", "in it, with everything below them that no other domain takes"),
                *_elements("excluded_", "left out of it"),
                _f("atomic", "bool", True, "It can't be split into smaller domains"),
                _f("available_supplies", "str", "SS_AON", "Other supplies its cells may use", is_list=True),
            ],
            list_name="domains",
            children=[
                ("supply_sets", "UpfSupplySet", "Its supply sets: primary and any others"),
                ("isolations", "UpfIsolation", "Its isolation strategies"),
                ("level_shifters", "UpfLevelShifter", "Its level shifter strategies"),
                ("retentions", "UpfRetention", "Its retention strategies"),
            ],
        ),
        _class(
            "UpfIsolation", "Isolation of a domain's boundary ports (set_isolation)",
            _strategy("iso")
            + _placement()
            + [
                _f("no_isolation", "bool", True, "Its ports must not be isolated"),
                _f("force_isolation", "bool", True, "Its ports are isolated even where it isn't needed"),
                _f("diff_supply_only", "bool", True, "Only ports whose driver and receiver have different supplies"),
                _f("clamp_values", "str", "0", "The values its outputs are held at: 0, 1, Z, latch, any or a value; one, or one per signal", is_list=True),
                _f("isolation_supplies", "str", "SS_AON", "The supplies of its cells; one, or one per signal", is_list=True),
                _f("power_net", "str", "VDD_AON", "Its cells' power net (-isolation_power_net)"),
                _f("ground_net", "str", "VSS", "Its cells' ground net (-isolation_ground_net)"),
            ],
            parents=[("domain", "UpfPowerDomain", "isolations")],
            children=[("controls", "UpfControlSignal", "Its isolation signals")],
        ),
        _class(
            "UpfLevelShifter", "Level shifting of a domain's boundary ports (set_level_shifter)",
            _strategy("ls")
            + _placement()
            + [
                _f("no_shift", "bool", True, "Its ports must not be level shifted"),
                _f("force_shift", "bool", True, "Its ports are level shifted even where it isn't needed"),
                _f("rule", "UpfShiftRule", "LOW_TO_HIGH", "The voltage differences it is for"),
                _f("threshold", "voltage", 0.05, "The smallest voltage difference that needs a level shifter", is_optional=True),
                _f("input_supply", "str", "SS_A", "The supply of its cells' input side"),
                _f("output_supply", "str", "SS_B", "The supply of its cells' output side"),
                _f("internal_supply", "str", "SS_C", "The supply of its cells' internal circuits"),
            ],
            parents=[("domain", "UpfPowerDomain", "level_shifters")],
        ),
        _class(
            "UpfRetention", "Registers of a domain that keep their state while it is off (set_retention)",
            _strategy("ret")
            + [
                _f("no_retention", "bool", True, "Its registers must not be retained"),
                _f("retention_supply", "str", "SS_AON", "The supply that keeps the state"),
                _f("power_net", "str", "VDD_AON", "The power net that keeps the state (-retention_power_net)"),
                _f("ground_net", "str", "VSS", "The ground net that keeps the state (-retention_ground_net)"),
                _f("save_condition", "str", "!clk", "Condition for saving"),
                _f("restore_condition", "str", "!clk", "Condition for restoring"),
                _f("retention_condition", "str", "!clk", "Condition for keeping the state"),
                _f("use_retention_as_primary", "bool", True, "The registers' outputs are driven from the retention supply"),
                _ref("instances", "Instance", "Cells already in the design that implement it", is_list=True, occurrence=True),
            ],
            parents=[("domain", "UpfPowerDomain", "retentions")],
            children=[("controls", "UpfControlSignal", "Its save and restore signals")],
        ),
        _class(
            "UpfControlSignal", "A logic signal that controls a strategy or a power switch",
            [
                _f("role", "UpfControlRole", "SAVE", "What it does"),
                _f("control_port", "str", "sleep", "The power switch's port it connects to"),
                _f("signal", "str", "u_ctl/iso_en", "The signal, by full name: a net, pin or port of the design, or a UPF logic net or port"),
                _f("sense", "UpfSense", "LOW", "When it is active"),
                _f("expression", "str", "sleep & !test", "What a power switch drives an acknowledge signal with"),
                _f("delay", "time", 1e-9, "How long after switching an acknowledge signal changes", is_optional=True),
                _ref("net", "Net", "The signal, if it's a net of the design", occurrence=True),
                _ref("pin", "Pin", "The signal, if it's an instance's pin", occurrence=True),
                _ref("port", "Port", "The signal, if it's a port of the design", occurrence=True),
            ],
            parents=[("isolation", "UpfIsolation", "controls"), ("retention", "UpfRetention", "controls"),
                     ("power_switch", "UpfPowerSwitch", "controls")],
        ),
    ]


def _supply_classes():
    return [
        _class(
            "UpfSupplyPort", "A supply port of a scope or of a power switch (create_supply_port)",
            [
                _name("u_core/VDD", "Its full name; a power switch's is SWITCH/PORT"),
                _f("direction", "UpfDirection", "OUT", "Its direction"),
                _ref("domain", "UpfPowerDomain", "The domain it was made for"),
                _ref("power_switch", "UpfPowerSwitch", "The power switch it's a port of"),
            ],
            list_name="supply_ports",
        ),
        _class(
            "UpfSupplyNet", "A supply net (create_supply_net)",
            [
                _name("u_core/VDD", "Its full name"),
                _ref("domains", "UpfPowerDomain", "The domains it was made for or is reused in", is_list=True),
                _f("resolution", "str", "parallel", "How several drivers combine: unresolved, one_hot, parallel, parallel_one_hot or a function",
                   default="unresolved"),
            ],
            list_name="supply_nets",
        ),
        _class(
            "UpfSupplySet", "Supplies that belong together, one per function (create_supply_set)",
            [
                _name("u_core/PD.primary", "Its full name; a domain's own is DOMAIN.HANDLE"),
                _f("handle", "str", "primary", "Its name within its domain; empty for one that isn't a domain's own"),
                _ref("same_as", "UpfSupplySet", "The supply set a domain's own one stands for (associate_supply_set)"),
                _f("reference_ground", "str", "VSS", "The net its voltages are measured from"),
            ],
            parents=[("intent", "UpfPowerIntent", "supply_sets"), ("domain", "UpfPowerDomain", "supply_sets")],
            children=[("functions", "UpfSupplyFunction", "Its supplies by function")],
        ),
        _class(
            "UpfSupplyFunction", "One supply of a supply set: power, ground or a bias",
            [
                _name("SS.power", "Its full name: SUPPLY_SET.FUNCTION"),
                _f("function", "str", "power", "power, ground, nwell, pwell, deepnwell, deeppwell or the file's own"),
                _ref("net", "UpfSupplyNet", "The supply net it is"),
                _ref("same_as", "UpfSupplyFunction", "The other supply set's function it is"),
            ],
            parents=[("supply_set", "UpfSupplySet", "functions")],
        ),
        _class(
            "UpfSupplyConnection", "A supply connected to supply ports and power pins (connect_supply_net, connect_supply_set)",
            [
                *_supply("What is connected"),
                _ref("to_ports", "UpfSupplyPort", "The supply ports it connects to", is_list=True),
                _ref("design_ports", "Port", "The design's own ports it connects to", is_list=True, occurrence=True),
                _ref("pin_cells", "Instance", "The instances of the power pins it connects to, one per pin_names entry", is_list=True,
                     occurrence=True, unset_elements=True),
                _f("pin_names", "str", "VDDL", "The names of those power pins on their instances", is_list=True),
                _f("pg_types", "str", "primary_power", "It connects to the power pins of these types, of the domain or cells below", is_list=True),
                _ref("domain", "UpfPowerDomain", "The domain whose cells' power pins it connects to"),
                _ref("cells", "Instance", "The instances, with all below them, whose power pins it connects to", is_list=True, occurrence=True),
                _ref("excluded_cells", "Instance", "Instances left out", is_list=True, occurrence=True),
                _f("whole_scope", "bool", True, "It connects to the power pins of every instance in its scope"),
                _f("rail", "str", "VDD_RAIL", "The kind of rail it connects to (-rail_connection)"),
            ],
            list_name="connections",
        ),
        _class(
            "UpfPowerSwitch", "A power switch (create_power_switch)",
            [
                _name("u_core/SW", "Its full name"),
                _ref("domain", "UpfPowerDomain", "The domain it is in"),
                _ref("input_ports", "UpfSupplyPort", "Its supply inputs", is_list=True),
                _ref("output_port", "UpfSupplyPort", "Its supply output"),
                _f("supply_set", "str", "SS_AON", "The supply set of its control circuits"),
                _ref("instances", "Instance", "Cells already in the design that implement it", is_list=True, occurrence=True),
            ],
            list_name="power_switches",
            tcl_plural="upf_power_switches",
            children=[("states", "UpfSwitchState", "Its states"), ("controls", "UpfControlSignal", "Its control and acknowledge signals")],
        ),
        _class(
            "UpfSwitchState", "A state of a power switch",
            [
                _f("state", "str", "on", "Its name"),
                _f("kind", "UpfSwitchStateKind", "OFF", "What the switch does in it"),
                _ref("input_port", "UpfSupplyPort", "The input connected to the output in it"),
                _f("expression", "str", "!sleep", "Its condition on the switch's control ports"),
            ],
            parents=[("power_switch", "UpfPowerSwitch", "states")],
        ),
    ]


def _state_classes():
    return [
        _class(
            "UpfSupplyState", "A named voltage of a supply, or off (add_port_state, add_supply_state)",
            [
                _f("state", "str", "nominal", "Its name"),
                *_supply("Whose state it is"),
                _f("is_off", "bool", True, "The supply is off in it"),
                *_volts(),
            ],
            list_name="supply_states",
        ),
        _class(
            "UpfPowerState", "A state of a supply set, a domain or another object (add_power_state)",
            [
                _name("u_core/PD.primary.ON", "Its full name: OBJECT.STATE"),
                _f("state", "str", "ON", "Its name"),
                _f("object_name", "str", "u_core/PD.primary", "Whose state it is, by full name"),
                _ref("supply_set", "UpfSupplySet", "The supply set whose state it is"),
                _ref("domain", "UpfPowerDomain", "The domain whose state it is"),
                _f("supply_expression", "str", "power == {FULL_ON 0.9}", "Its condition on supplies"),
                _f("logic_expression", "str", "sleep == 1'b0", "Its condition on signals and other states"),
                _f("simstate", "str", "NORMAL", "How simulation treats it"),
                _f("illegal", "bool", True, "The design must not be in it"),
            ],
            list_name="power_states",
            children=[("terms", "UpfStateTerm", "The supplies and other states its expressions name")],
        ),
        _class(
            "UpfStateTerm", "What a power state says of one supply or of another object's state",
            [
                _f("object_name", "str", "u_core/PD.primary.power", "The supply or object, by full name"),
                _f("negated", "bool", True, "It must not be so (!=)"),
                _f("is_supply", "bool", True, "It's about a supply: its status and voltage"),
                _f("status", "UpfSupplyStatus", "FULL_ON", "Whether the supply is on"),
                *_volts(),
                _f("state", "str", "ON", "The other object's state"),
                _ref("function", "UpfSupplyFunction", "The supply, if it's a supply set's function"),
                _ref("net", "UpfSupplyNet", "The supply, if it's a supply net"),
                _ref("port", "UpfSupplyPort", "The supply, if it's a supply port"),
                _ref("supply_set", "UpfSupplySet", "The other object, if it's a supply set"),
                _ref("domain", "UpfPowerDomain", "The other object, if it's a domain"),
            ],
            parents=[("power_state", "UpfPowerState", "terms")],
        ),
        _class(
            "UpfPst", "A power state table (create_pst)",
            [
                _name("top_pst", "Its full name"),
                _f("supplies", "str", "VDD", "Its columns: supply ports, nets and functions, by full name", is_list=True),
            ],
            list_name="psts",
            children=[("states", "UpfPstState", "Its rows")],
        ),
        _class(
            "UpfPstState", "A row of a power state table (add_pst_state)",
            [
                _name("top_pst.run", "Its full name: TABLE.STATE"),
                _f("state", "str", "run", "Its name"),
                _f("supply_states", "str", "nominal", "Each supply's state, in the table's order; * for any", is_list=True),
            ],
            parents=[("pst", "UpfPst", "states")],
        ),
        _class(
            "UpfVariation", "How far supplies vary from their voltage (set_variation)",
            [
                _f("supplies", "str", "VDD", "The supplies, by full name", is_list=True),
                _f("range", "double", 0.9, "The range as the command gave it, lowest first", is_list=True),
            ],
            list_name="variations",
        ),
    ]


def _other_classes():
    return [
        _class(
            "UpfCellMapping", "Library cells that implement strategies or switches (map_ commands, use_interface_cell)",
            [
                _f("kind", "UpfMappingKind", "ISOLATION", "What it is for"),
                _f("strategies", "str", "PD.iso", "The strategies or power switches, by full name", is_list=True),
                _ref("domain", "UpfPowerDomain", "Their domain"),
                _f("lib_cells", "str", "ISO_X1", "The library cells to use", is_list=True),
                *_elements("", "it is limited to"),
                _f("port_map", "str", "{en iso_en}", "The cells' ports and what they connect to, as the command gave them", is_list=True),
            ],
            list_name="cell_mappings",
        ),
        _class(
            "UpfPortAttribute", "Supplies and attributes of ports (set_port_attributes)",
            [
                *_elements(),
                *_elements("excluded_", "it leaves out"),
                _f("applies_to", "UpfBoundary", "INPUTS", "Which ports of the instances it applies to, when the command says", is_optional=True),
                _f("driver_supply", "str", "SS_A", "The supply of what drives the ports from outside"),
                _f("receiver_supply", "str", "SS_B", "The supply of what receives the ports outside"),
                _f("repeater_supply", "str", "SS_C", "The supply of repeaters on the ports"),
                _f("related_power_port", "str", "VDD", "The ports' power port"),
                _f("related_ground_port", "str", "VSS", "The ports' ground port"),
                _f("related_bias_ports", "str", "VNW", "The ports' bias ports", is_list=True),
                _f("pg_type", "str", "primary_power", "The ports' power pin type"),
                _f("clamp_value", "str", "0", "The value the ports must be isolated to"),
                _f("feedthrough", "bool", True, "The ports are connected to each other inside"),
                _f("unconnected", "bool", True, "The ports aren't connected inside"),
                _f("is_isolated", "bool", True, "The ports are isolated inside"),
                _f("is_analog", "bool", True, "The ports are analog"),
                *_attributes(),
            ],
            list_name="port_attributes",
        ),
        _class(
            "UpfDesignAttribute", "Attributes of instances or models (set_design_attributes)",
            [
                *_elements(),
                _f("models", "str", "RAM64", "The models it applies to", is_list=True),
                _f("is_leaf_cell", "bool", True, "They are treated as leaf cells"),
                _f("is_macro_cell", "bool", True, "They are macros"),
                *_attributes(),
            ],
            list_name="design_attributes",
        ),
        _class(
            "UpfLogicNet", "A control net made in UPF (create_logic_net)",
            [
                _name("u_core/iso_en", "Its full name"),
                _f("connected_to", "str", "u_ctl/iso_en", "What connect_logic_net connects it to, by full name: nets, pins and ports of the design, or UPF logic ports",
                   is_list=True),
                _ref("nets", "Net", "The nets of the design it connects to", is_list=True, occurrence=True),
                _ref("pins", "Pin", "The instance pins it connects to", is_list=True, occurrence=True),
                _ref("ports", "Port", "The ports of the design it connects to", is_list=True, occurrence=True),
            ],
            list_name="logic_nets",
        ),
        _class(
            "UpfLogicPort", "A control port made in UPF (create_logic_port)",
            [
                _name("u_core/iso_en", "Its full name"),
                _f("direction", "UpfDirection", "OUT", "Its direction"),
            ],
            list_name="logic_ports",
        ),
        _class(
            "UpfCommand", "A UPF command that was read but has no effect here",
            [
                _f("command", "str", "bind_checker", "Its name"),
                _f("text", "str", "bind_checker chk -module m", "The whole command, after Tcl substitution"),
            ],
            list_name="commands",
        ),
    ]


def _intent():
    return Klass(
        name="UpfPowerIntent",
        description="The design's power intent: one object, upf_power_intent:upf, made by the first UPF command",
        tcl_create=False,
        tcl_update=False,
        fields=[
            _name("upf", "Always upf: there is one"),
            Field(name="design", description="The top design it is for", type="Design", is_optional=True),
            _f("version", "str", "3.1", "The UPF version the files declare (upf_version)"),
            _f("files", "str", "/work/top.upf", "The files read, in order", is_list=True),
            _f("current_scope", "str", "u_core", "The scope the next command runs in, as a path from the top design (set_scope)"),
            _f("root_scope", "str", "u_core", "The scope that / means: the top design, or the one a file is being loaded into"),
            _f("power_model", "str", "RAM_MODEL", "The power model whose commands are being read; they aren't about this design"),
            _f("last_sequence", "int", 42, "How many commands have run"),
        ]
        + [Field(name=list_name, description=f"Its {list_name.replace('_', ' ')}", type=name, is_list=True, is_child=True)
           for name, list_name in _CHILDREN]
        # A supply set is the intent's own or a domain's, so it isn't in _CHILDREN.
        + [Field(name="supply_sets", description="Its supply sets that aren't a domain's own", type="UpfSupplySet", is_list=True, is_child=True)],
    )


def extend(schema):
    _CHILDREN.clear()
    children = _domain_classes() + _supply_classes() + _state_classes() + _other_classes()
    schema.classes.extend(_enums() + [_intent()] + children)
