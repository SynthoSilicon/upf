# upf

Power intent for [Layout Engine](https://github.com/SynthoSilicon/layout_engine):
reads UPF (IEEE 1801) files into database objects that other extensions can use.

```tcl
read_verilog -netlist -library lib cells.v top.v
link
current_schematic [get_schematics -of design:lib/top]
read_upf top.upf
get_properties [get_upf_power_domains] .name
```

- Power domains, supply ports, nets and sets, power switches, supply and power
  states, isolation, level shifter and retention strategies, with every name
  looked up in the design. Reads files written for UPF 1.0 to 4.0.
- Loads block files into their scopes (`load_upf -scope`).
- Saved with the design, and undoable.
- Commands without an effect here are kept, with a warning.

It doesn't check the intent against the netlist, or insert cells.

- [`docs/COMMANDS.md`](docs/COMMANDS.md): the Tcl commands, and the UPF
  commands and options that are read
- [`docs/OBJECTS.md`](docs/OBJECTS.md): the database objects
- [`docs/MESSAGES.md`](docs/MESSAGES.md): every message

## Using it

Add it to a Layout Engine project's `le_project.toml` and run `le install`:

```toml
[extensions]
upf = { github = "SynthoSilicon/upf", rev = "<commit>" }
```

From another extension's C++, include `upf/intent.hpp`.

## Working on it

`le install`, then `le test upf`. [`AGENTS.md`](AGENTS.md) has the details.

## License

Apache-2.0: see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).
