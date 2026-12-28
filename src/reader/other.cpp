// Cell mappings, attributes, and logic nets and ports made in UPF.

#include "reader/context.hpp"

#include "upf/util/tcl_list.hpp"

#include <format>
#include <tuple>

namespace upf::reader
{
    namespace
    {
        // map_..._cell, map_power_switch and use_interface_cell.
        Result<std::string> map_cells(Context &ctx, const Args &args, le::UpfMappingKind kind)
        {
            le::UpfCellMappingData data{};
            data.intent = ctx.intent();
            data.kind = kind;
            if (args.has("-domain"))
            {
                const auto domain = ctx.domain(args.text("-domain"));
                UPF_TRY(domain);
                data.domain = *domain;
            }
            const le::Root &root = ctx.root();
            std::vector<std::string> names = args.list("-strategy");
            if (kind != le::UpfMappingKind::ANY)
            {
                auto given = util::split_tcl_list(args.text("strategies"));
                UPF_TRY(given);
                names = *std::move(given);
            }
            for (const std::string &name : names)
            {
                const std::string full =
                    data.domain.valid() && kind != le::UpfMappingKind::POWER_SWITCH ? std::format("{}.{}", root.get_upf_power_domain(data.domain)->name, name) : ctx.full(name);
                const bool any = kind == le::UpfMappingKind::ANY;
                const bool found = ((any || kind == le::UpfMappingKind::ISOLATION) && root.get_upf_isolation_by_name(full).valid()) ||
                                   ((any || kind == le::UpfMappingKind::LEVEL_SHIFTER) && root.get_upf_level_shifter_by_name(full).valid()) ||
                                   (kind == le::UpfMappingKind::RETENTION && root.get_upf_retention_by_name(full).valid()) ||
                                   (kind == le::UpfMappingKind::POWER_SWITCH && root.get_upf_power_switch_by_name(full).valid());
                if (!found)
                    return fail("UPF-011", std::format("there is no {} {}", kind == le::UpfMappingKind::POWER_SWITCH ? "power switch" : "strategy", full));
                data.strategies.push_back(full);
            }
            data.lib_cells = args.list("-lib_cells");
            auto elements = ctx.elements(args.list("-elements"));
            UPF_TRY(elements);
            data.elements = std::move(elements->names);
            data.cells = std::move(elements->cells);
            data.pins = std::move(elements->pins);
            data.ports = std::move(elements->ports);
            data.port_map = args.list("-port_map");
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_cell_mapping(std::move(data))));
            return "";
        }

        template <class Data>
        void add_attributes(const Args &args, Data &data)
        {
            for (std::vector<std::string> &attribute : args.lists("-attribute"))
            {
                data.attribute_names.push_back(std::move(attribute[0]));
                data.attribute_values.push_back(std::move(attribute[1]));
            }
        }

        Result<std::string> set_port_attributes(Context &ctx, const Args &args)
        {
            le::UpfPortAttributeData data{};
            data.intent = ctx.intent();
            for (const char *option : {"-elements", "-ports"})
            {
                auto elements = ctx.elements(args.list(option));
                UPF_TRY(elements);
                data.elements.insert(data.elements.end(), elements->names.begin(), elements->names.end());
                data.cells.insert(data.cells.end(), elements->cells.begin(), elements->cells.end());
                data.pins.insert(data.pins.end(), elements->pins.begin(), elements->pins.end());
                data.ports.insert(data.ports.end(), elements->ports.begin(), elements->ports.end());
            }
            for (const char *option : {"-exclude_elements", "-exclude_ports"})
            {
                auto elements = ctx.elements(args.list(option));
                UPF_TRY(elements);
                data.excluded_elements.insert(data.excluded_elements.end(), elements->names.begin(), elements->names.end());
                data.excluded_cells.insert(data.excluded_cells.end(), elements->cells.begin(), elements->cells.end());
                data.excluded_pins.insert(data.excluded_pins.end(), elements->pins.begin(), elements->pins.end());
                data.excluded_ports.insert(data.excluded_ports.end(), elements->ports.begin(), elements->ports.end());
            }
            if (args.has("-applies_to"))
            {
                const std::string word = lower(args.text("-applies_to"));
                if (word != "inputs" && word != "outputs" && word != "both")
                    return fail("UPF-003", std::format("set_port_attributes -applies_to: '{}' isn't inputs, outputs or both", args.text("-applies_to")));
                data.applies_to = word == "inputs" ? le::UpfBoundary::INPUTS : word == "outputs" ? le::UpfBoundary::OUTPUTS : le::UpfBoundary::BOTH;
            }
            for (const auto &[option, old_option, field] : {std::tuple{"-driver_supply", "-driver_supply_set", &data.driver_supply},
                                                            std::tuple{"-receiver_supply", "-receiver_supply_set", &data.receiver_supply},
                                                            std::tuple{"-repeater_supply", "-repeater_supply_set", &data.repeater_supply}})
                if (const auto given = args.first_of({option, old_option}); !given.empty())
                {
                    auto supply = ctx.supply_of(args.text(given));
                    UPF_TRY(supply);
                    *field = *std::move(supply);
                }
            data.related_power_port = args.text("-related_power_port");
            data.related_ground_port = args.text("-related_ground_port");
            data.related_bias_ports = args.list("-related_bias_ports");
            data.pg_type = args.text("-pg_type");
            data.clamp_value = args.text("-clamp_value");
            data.feedthrough = args.flag("-feedthrough");
            data.unconnected = args.flag("-unconnected");
            data.is_isolated = args.flag("-is_isolated");
            data.is_analog = args.flag("-is_analog");
            add_attributes(args, data);
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_port_attribute(std::move(data))));
            return "";
        }

        Result<std::string> set_design_attributes(Context &ctx, const Args &args)
        {
            le::UpfDesignAttributeData data{};
            data.intent = ctx.intent();
            auto elements = ctx.elements(args.list("-elements"));
            UPF_TRY(elements);
            data.elements = std::move(elements->names);
            data.cells = std::move(elements->cells);
            data.pins = std::move(elements->pins);
            data.ports = std::move(elements->ports);
            data.models = args.list("-models");
            data.is_leaf_cell = args.flag("-is_leaf_cell");
            data.is_macro_cell = args.flag("-is_macro_cell");
            add_attributes(args, data);
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_design_attribute(std::move(data))));
            return "";
        }

        Result<std::string> create_logic_net(Context &ctx, const Args &args)
        {
            auto name = ctx.new_name(args.text("name"));
            UPF_TRY(name);
            if (ctx.root().get_upf_logic_net_by_name(*name).valid())
                return exists("logic net", *name);
            le::UpfLogicNetData data{};
            data.intent = ctx.intent();
            data.name = *std::move(name);
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_logic_net(std::move(data))));
            return args.text("name");
        }

        Result<std::string> create_logic_port(Context &ctx, const Args &args)
        {
            auto name = ctx.new_name(args.text("name"));
            UPF_TRY(name);
            if (ctx.root().get_upf_logic_port_by_name(*name).valid())
                return exists("logic port", *name);
            const std::string way = lower(args.text("-direction"));
            if (!way.empty() && way != "in" && way != "out" && way != "inout")
                return fail("UPF-003", std::format("create_logic_port -direction: '{}' isn't in, out or inout", args.text("-direction")));
            le::UpfLogicPortData data{};
            data.intent = ctx.intent();
            data.name = *std::move(name);
            data.direction = way == "out" ? le::UpfDirection::OUT : way == "inout" ? le::UpfDirection::INOUT : le::UpfDirection::IN;
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_logic_port(std::move(data))));
            return args.text("name");
        }

        Result<std::string> connect_logic_net(Context &ctx, const Args &args)
        {
            const std::string name = ctx.full(args.text("net"));
            const auto id = ctx.root().get_upf_logic_net_by_name(name);
            if (!id.valid())
                return fail("UPF-011", std::format("there is no logic net {}", name));
            le::UpfLogicNetChanges changes;
            const le::UpfLogicNetData &net = *ctx.root().get_upf_logic_net(id);
            changes.connected_to = net.connected_to;
            changes.nets = net.nets;
            changes.pins = net.pins;
            changes.ports = net.ports;
            for (const std::string &port : args.list("-ports"))
            {
                auto signal = ctx.signal(port);
                UPF_TRY(signal);
                changes.connected_to->push_back(std::move(signal->name));
                if (signal->net.id.valid())
                    changes.nets->push_back(std::move(signal->net));
                if (signal->pin.id.valid())
                    changes.pins->push_back(std::move(signal->pin));
                if (signal->port.id.valid())
                    changes.ports->push_back(std::move(signal->port));
            }
            changes.source = ctx.changed_at(net.source);
            UPF_TRY(edited(ctx.view().update_upf_logic_net(id, std::move(changes))));
            return "";
        }
    }

    void add_other_commands(Commands &commands)
    {
        const auto mapping = [&](const char *name, le::UpfMappingKind kind)
        {
            const bool interface = kind == le::UpfMappingKind::ANY;
            Spec spec{.options = {{.name = "-domain", .required = kind != le::UpfMappingKind::POWER_SWITCH},
                                  {"-lib_cells", Type::list},
                                  {"-elements", Type::list},
                                  {"-port_map", Type::list},
                                  {.name = "-exclude_elements", .type = Type::list, .unused = true},
                                  {.name = "-lib_cell_type", .unused = true},
                                  {.name = "-lib_model_name", .unused = true},
                                  {.name = "-port", .type = Type::list, .repeatable = true, .unused = true}},
                      .positionals = {{interface ? "name" : "strategies"}}};
            if (interface)
                for (const Option &option : std::initializer_list<Option>{{.name = "-strategy", .type = Type::list, .required = true},
                                                                          {.name = "-map", .type = Type::list, .unused = true},
                                                                          {.name = "-applies_to_clamp", .unused = true},
                                                                          {.name = "-force_function", .type = Type::flag, .unused = true},
                                                                          {.name = "-inverter_supply_set", .type = Type::list, .unused = true}})
                    spec.options.push_back(option);
            commands[name] = {.spec = std::move(spec), .run = [kind](Context &ctx, const Args &args) { return map_cells(ctx, args, kind); }, .run_raw = {}};
        };
        mapping("map_isolation_cell", le::UpfMappingKind::ISOLATION);
        mapping("map_level_shifter_cell", le::UpfMappingKind::LEVEL_SHIFTER);
        mapping("map_retention_cell", le::UpfMappingKind::RETENTION);
        mapping("map_power_switch", le::UpfMappingKind::POWER_SWITCH);
        mapping("use_interface_cell", le::UpfMappingKind::ANY);
        commands["set_port_attributes"] = {
            .spec = {.options = {{"-model"},
                                 {"-elements", Type::list},
                                 {"-exclude_elements", Type::list},
                                 {"-ports", Type::list},
                                 {"-exclude_ports", Type::list},
                                 {"-applies_to"},
                                 {.name = "-attribute", .type = Type::attribute, .repeatable = true},
                                 {"-driver_supply"},
                                 {"-driver_supply_set"},
                                 {"-receiver_supply"},
                                 {"-receiver_supply_set"},
                                 {"-repeater_supply"},
                                 {"-repeater_supply_set"},
                                 {"-related_power_port"},
                                 {"-related_ground_port"},
                                 {"-related_bias_ports", Type::list},
                                 {"-pg_type"},
                                 {"-clamp_value"},
                                 {"-feedthrough", Type::flag},
                                 {"-unconnected", Type::flag},
                                 {"-is_isolated", Type::flag},
                                 {"-is_analog", Type::flag},
                                 {.name = "-literal_supply", .unused = true},
                                 {.name = "-sink_off_clamp", .unused = true},
                                 {.name = "-source_off_clamp", .unused = true},
                                 {.name = "-transitive", .type = Type::boolean, .unused = true}},
                     .positionals = {}},
            .run = set_port_attributes,
            .run_raw = {}};
        commands["set_design_attributes"] = {
            .spec = {.options = {{"-elements", Type::list},
                                 {"-models", Type::list},
                                 {.name = "-attribute", .type = Type::attribute, .repeatable = true},
                                 {"-is_leaf_cell", Type::boolean},
                                 {"-is_macro_cell", Type::boolean},
                                 {.name = "-is_hard_macro", .type = Type::boolean, .unused = true},
                                 {.name = "-is_soft_macro", .type = Type::boolean, .unused = true},
                                 {.name = "-is_refinable_macro", .type = Type::boolean, .unused = true},
                                 {.name = "-exclude_elements", .type = Type::list, .unused = true},
                                 {.name = "-switch_type", .unused = true}},
                     .positionals = {}},
            .run = set_design_attributes,
            .run_raw = {}};
        commands["create_logic_net"] = {.spec = {.options = {}, .positionals = {{"name"}}}, .run = create_logic_net, .run_raw = {}};
        commands["create_logic_port"] = {
            .spec = {.options = {{"-direction"}}, .positionals = {{"name"}}}, .run = create_logic_port, .run_raw = {}};
        commands["connect_logic_net"] = {.spec = {.options = {{.name = "-ports", .type = Type::list, .required = true},
                                                              {.name = "-reconnect", .type = Type::flag, .unused = true}},
                                                  .positionals = {{"net"}}},
                                         .run = connect_logic_net,
                                         .run_raw = {}};
    }
}
