// Supply ports, nets and sets, their connections, and power switches.

#include "reader/supplies.hpp"

#include "upf/intent.hpp"
#include "upf/util/tcl_list.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace upf::reader
{
    Result<le::UpfSupplySetId> domain_supply_set(Context &ctx, le::UpfPowerDomainId domain, const std::string &handle)
    {
        if (handle.empty() || handle.find_first_of("/. \t") != std::string::npos)
            return fail("UPF-003", std::format("'{}' isn't a name for a domain's supply set", handle));
        const std::string name = std::format("{}.{}", ctx.root().get_upf_power_domain(domain)->name, handle);
        if (const auto id = ctx.root().get_upf_supply_set_by_name(name); id.valid())
            return id;
        le::UpfSupplySetData data{};
        data.domain = domain;
        data.name = name;
        data.handle = handle;
        UPF_TRY(ctx.stamp(data));
        return edited(ctx.view().create_upf_supply_set(std::move(data)));
    }

    Result<void> associate(Context &ctx, le::UpfSupplySetId own, le::UpfSupplySetId other)
    {
        const le::Root &root = ctx.root();
        const le::UpfSupplySetData &data = *root.get_upf_supply_set(own);
        const std::string &other_name = root.get_upf_supply_set(other)->name;
        if (data.same_as == other)
            return {};
        if (const le::UpfSupplySetData *now = root.get_upf_supply_set(data.same_as))
            return fail("UPF-013", std::format("{} is already {}, so it can't be {} too", data.name, now->name, other_name));
        for (le::UpfSupplySetId at = other; root.get_upf_supply_set(at); at = root.get_upf_supply_set(at)->same_as)
            if (at == own)
                return fail("UPF-013", std::format("{} can't be {}, which is already it", data.name, other_name));
        for (const le::UpfSupplyFunctionId id : root.get_upf_supply_set_functions(own))
        {
            const le::UpfSupplyFunctionData &function = *root.get_upf_supply_function(id);
            if (root.get_upf_supply_net(function.net) || root.get_upf_supply_function(function.same_as))
                return fail("UPF-013", std::format("{} already has a supply for its {}, so it can't be {}", data.name, function.function, other_name));
        }
        le::UpfSupplySetChanges changes;
        changes.same_as = other;
        changes.source = ctx.changed_at(data.source);
        UPF_TRY(edited(ctx.view().update_upf_supply_set(own, std::move(changes))));
        // Functions the other set was given from this one could now go round in
        // a loop, through any of this set's. The failed command is rolled back.
        for (const le::UpfSupplyFunctionId id : root.get_upf_supply_set_functions(own))
        {
            std::vector<le::UpfSupplyFunctionId> seen{id};
            while (const auto next = next_function(root, seen.back()))
            {
                if (std::ranges::contains(seen, *next))
                    return fail("UPF-013", std::format("{} can't be {}, which already gets its {} from it", root.get_upf_supply_set(own)->name,
                                                       root.get_upf_supply_set(other)->name, root.get_upf_supply_function(id)->function));
                seen.push_back(*next);
            }
        }
        return {};
    }

    Result<void> set_function(Context &ctx, le::UpfSupplySetId set, const std::string &function, const std::string &supply)
    {
        if (function.empty() || function.find_first_of("/. \t") != std::string::npos)
            return fail("UPF-003", std::format("'{}' isn't a name for a supply set's function", function));
        auto to = ctx.supply(supply);
        UPF_TRY(to);
        const le::Root &root = ctx.root();
        if (to->port.valid())
            return fail("UPF-003", std::format("{} is a supply port: a supply set's function takes a supply net", to->name));
        const std::string set_name = root.get_upf_supply_set(set)->name;
        if (const le::UpfSupplySetData *other = root.get_upf_supply_set(root.get_upf_supply_set(set)->same_as))
            return fail("UPF-013", std::format("{} is {}, so its {} can't be {}", set_name, other->name, function, to->name));
        const auto id = ctx.function(set, function);
        UPF_TRY(id);
        const le::UpfSupplyFunctionData &data = *root.get_upf_supply_function(*id);
        const le::UpfSupplyNetData *net = root.get_upf_supply_net(data.net);
        const le::UpfSupplyFunctionData *same = root.get_upf_supply_function(data.same_as);
        if ((net && data.net == to->net) || (same && data.same_as == to->function))
            return {};
        if (net || same)
            return fail("UPF-013", std::format("{} is already {}, so it can't be {} too", data.name, net ? net->name : same->name, to->name));
        le::UpfSupplyFunctionChanges changes;
        if (to->net.valid())
            changes.net = to->net;
        else
        {
            if (resolve_function(root, to->function) == Supply(*id))
                return fail("UPF-013", std::format("{} can't be {}, which is already it", data.name, to->name));
            changes.same_as = to->function;
        }
        changes.source = ctx.changed_at(data.source);
        return edited(ctx.view().update_upf_supply_function(*id, std::move(changes)));
    }

    namespace
    {
        // Each standard function with the power pins it feeds unless told otherwise.
        constexpr std::array default_pins{std::pair{"power", "primary_power"}, std::pair{"ground", "primary_ground"}, std::pair{"nwell", "nwell"},
                                          std::pair{"pwell", "pwell"},         std::pair{"deepnwell", "deepnwell"},   std::pair{"deeppwell", "deeppwell"}};

        Result<le::UpfDirection> direction(std::string_view command, const std::string &text)
        {
            const std::string word = lower(text);
            if (word.empty() || word == "in")
                return le::UpfDirection::IN;
            if (word == "out")
                return le::UpfDirection::OUT;
            if (word == "inout")
                return le::UpfDirection::INOUT;
            return fail("UPF-003", std::format("{} -direction: '{}' isn't in, out or inout", command, text));
        }

        Result<std::string> create_supply_port(Context &ctx, const Args &args)
        {
            le::UpfSupplyPortData data{};
            auto name = ctx.new_name(args.text("name"));
            UPF_TRY(name);
            if (ctx.root().get_upf_supply_port_by_name(*name).valid())
                return exists("supply port", *name);
            const auto way = direction("create_supply_port", args.text("-direction"));
            UPF_TRY(way);
            if (args.has("-domain"))
            {
                const auto domain = ctx.domain(args.text("-domain"));
                UPF_TRY(domain);
                data.domain = *domain;
            }
            data.intent = ctx.intent();
            data.name = *std::move(name);
            data.direction = *way;
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_supply_port(std::move(data))));
            return args.text("name");
        }

        Result<std::string> create_supply_net(Context &ctx, const Args &args)
        {
            auto name = ctx.new_name(args.text("name"));
            UPF_TRY(name);
            le::UpfPowerDomainId domain;
            if (args.has("-domain"))
            {
                const auto found = ctx.domain(args.text("-domain"));
                UPF_TRY(found);
                domain = *found;
            }
            if (const auto id = ctx.root().get_upf_supply_net_by_name(*name); id.valid())
            {
                if (!args.flag("-reuse"))
                    return exists("supply net", *name);
                const le::UpfSupplyNetData &net = *ctx.root().get_upf_supply_net(id);
                if (domain.valid() && !std::ranges::contains(net.domains, domain))
                {
                    le::UpfSupplyNetChanges changes;
                    changes.domains = net.domains;
                    changes.domains->push_back(domain);
                    changes.source = ctx.changed_at(net.source);
                    UPF_TRY(edited(ctx.view().update_upf_supply_net(id, std::move(changes))));
                }
                return args.text("name");
            }
            if (args.flag("-reuse"))
                return fail("UPF-011", std::format("create_supply_net -reuse: there is no supply net {}", *name));
            le::UpfSupplyNetData data{};
            data.intent = ctx.intent();
            data.name = *std::move(name);
            if (domain.valid())
                data.domains.push_back(domain);
            data.resolution = args.has("-resolve") ? args.text("-resolve") : "unresolved";
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_supply_net(std::move(data))));
            return args.text("name");
        }

        Result<std::string> create_supply_set(Context &ctx, const Args &args)
        {
            const std::string given = args.text("name");
            le::UpfSupplySetId id;
            if (args.flag("-update"))
            {
                const auto found = ctx.supply_set(given);
                UPF_TRY(found);
                id = *found;
            }
            else
            {
                auto name = ctx.new_name(given);
                UPF_TRY(name);
                if (ctx.root().get_upf_supply_set_by_name(*name).valid())
                    return exists("supply set", *name);
                if (name->substr(name->rfind('/') + 1).contains('.'))
                    return fail("UPF-003", std::format("'{}' isn't a name for a supply set: a . belongs to a domain's own", given));
                le::UpfSupplySetData data{};
                data.intent = ctx.intent();
                data.name = *std::move(name);
                UPF_TRY(ctx.stamp(data));
                const auto made = edited(ctx.view().create_upf_supply_set(std::move(data)));
                UPF_TRY(made);
                id = *made;
            }
            for (const std::vector<std::string> &function : args.lists("-function"))
            {
                if (function.empty() || function.size() > 2)
                    return fail("UPF-003", "create_supply_set -function: expected a function and a supply net");
                if (function.size() == 1)
                    UPF_TRY(ctx.function(id, function[0]));
                else
                    UPF_TRY(set_function(ctx, id, function[0], function[1]));
            }
            if (args.has("-reference_gnd"))
            {
                auto ground = ctx.supply(args.text("-reference_gnd"));
                UPF_TRY(ground);
                le::UpfSupplySetChanges changes;
                changes.reference_ground = ground->name;
                changes.source = ctx.changed_at(ctx.root().get_upf_supply_set(id)->source);
                UPF_TRY(edited(ctx.view().update_upf_supply_set(id, std::move(changes))));
            }
            return given;
        }

        Result<std::string> associate_supply_set(Context &ctx, const Args &args)
        {
            const auto other = ctx.supply_set(args.text("supply_set"));
            UPF_TRY(other);
            const std::string handle = args.text("-handle");
            // DOMAIN.HANDLE, whose handle may be the file's own.
            const std::size_t dot = handle.rfind('.');
            if (dot == std::string::npos)
                return fail("UPF-003", std::format("associate_supply_set -handle: '{}' isn't DOMAIN.HANDLE", handle));
            const auto domain = ctx.domain(handle.substr(0, dot));
            UPF_TRY(domain);
            const auto own = domain_supply_set(ctx, *domain, handle.substr(dot + 1));
            UPF_TRY(own);
            UPF_TRY(associate(ctx, *own, *other));
            return "";
        }

        // A connection's supply, stamped.
        Result<le::UpfSupplyConnectionData> connection(Context &ctx, const SupplyRef &supply)
        {
            le::UpfSupplyConnectionData data{};
            data.intent = ctx.intent();
            data.supply = supply.name;
            data.net = supply.net;
            data.function = supply.function;
            data.port = supply.port;
            UPF_TRY(ctx.stamp(data));
            return data;
        }

        // Adds what a -ports or -pins name is: a supply port, a port of the
        // design, or a power pin, which the netlist needn't have.
        Result<void> connect_to(Context &ctx, const std::string &name, le::UpfSupplyConnectionData &data)
        {
            const le::Root &root = ctx.root();
            const std::string full = ctx.full(name);
            if (const auto port = root.get_upf_supply_port_by_name(full); port.valid())
            {
                data.to_ports.push_back(port);
                return {};
            }
            std::optional<std::pair<Occ<le::InstanceId>, std::string>> leaf_pin;
            const bool found = ctx.walk(full,
                                        [&](const Level &level, const std::string &last)
                                        {
                                            if (level.schematic.valid())
                                                if (const auto port = root.get_port_by_name(level.schematic, last); port.valid())
                                                {
                                                    data.design_ports.push_back({port, level.inside});
                                                    return true;
                                                }
                                            if (!level.instance.valid())
                                                return false;
                                            const bool cell = !level.schematic.valid() || root.get_schematic_instances(level.schematic).empty();
                                            if (!cell && !root.get_pin_by_name(level.instance, last).valid())
                                                return false;
                                            leaf_pin.emplace(Occ<le::InstanceId>{level.instance, level.outside}, last);
                                            return true;
                                        });
            if (!found)
                return fail("UPF-010", std::format("there is no supply port, port or power pin {}", full));
            if (leaf_pin)
            {
                data.pin_cells.push_back(std::move(leaf_pin->first));
                data.pin_names.push_back(std::move(leaf_pin->second));
            }
            return {};
        }

        Result<std::string> connect_supply_net(Context &ctx, const Args &args)
        {
            auto supply = ctx.supply(args.text("net"));
            UPF_TRY(supply);
            auto data = connection(ctx, *supply);
            UPF_TRY(data);
            for (const char *option : {"-ports", "-pins"})
                for (const std::vector<std::string> &names : args.lists(option))
                    for (const std::string &name : names)
                        UPF_TRY(connect_to(ctx, name, *data));
            data->rail = args.text("-rail_connection");
            std::vector<Occ<le::InstanceId>> cells;
            if (args.has("-cells"))
            {
                auto found = ctx.cells(args.list("-cells"));
                UPF_TRY(found);
                cells = *std::move(found);
            }
            if (args.has("-domain"))
            {
                const auto domain = ctx.domain(args.text("-domain"));
                UPF_TRY(domain);
                data->domain = *domain;
            }
            const auto types = args.lists("-pg_type");
            if (types.empty())
            {
                if ((args.has("-cells") || args.has("-domain")) && data->rail.empty() && data->pin_names.empty() && data->to_ports.empty() &&
                    data->design_ports.empty())
                    return fail("UPF-004", "connect_supply_net: -cells and -domain need -pg_type or -rail_connection");
                data->cells = std::move(cells);
                UPF_TRY(edited(ctx.view().create_upf_supply_connection(*std::move(data))));
                return "";
            }
            if (!data->pin_names.empty() || !data->to_ports.empty() || !data->design_ports.empty())
            {
                le::UpfSupplyConnectionData ports = *data;
                ports.domain = {};
                UPF_TRY(edited(ctx.view().create_upf_supply_connection(std::move(ports))));
                data->pin_cells.clear();
                data->pin_names.clear();
                data->to_ports.clear();
                data->design_ports.clear();
            }
            // One connection per -pg_type {types ?elements?}.
            for (const std::vector<std::string> &type : types)
            {
                if (type.empty() || type.size() > 2)
                    return fail("UPF-003", "connect_supply_net -pg_type: expected power pin types and elements");
                le::UpfSupplyConnectionData one = *data;
                auto names = util::split_tcl_list(type[0]);
                UPF_TRY(names);
                one.pg_types = *std::move(names);
                one.cells = cells;
                if (type.size() == 2)
                {
                    const auto elements = util::split_tcl_list(type[1]);
                    UPF_TRY(elements);
                    auto found = ctx.elements(*elements);
                    UPF_TRY(found);
                    if (!found->pins.empty() || !found->ports.empty())
                        return fail("UPF-003", "connect_supply_net -pg_type: its elements must be instances");
                    if (found->top)
                        one.whole_scope = true;
                    one.cells.insert(one.cells.end(), found->cells.begin(), found->cells.end());
                }
                if (one.cells.empty() && !one.domain.valid() && !one.whole_scope)
                    return fail("UPF-004", "connect_supply_net -pg_type: say which instances, with elements, -cells or -domain");
                UPF_TRY(edited(ctx.view().create_upf_supply_connection(std::move(one))));
            }
            return "";
        }

        Result<std::string> connect_supply_set(Context &ctx, const Args &args)
        {
            const auto set = ctx.supply_set(args.text("supply_set"));
            UPF_TRY(set);
            auto elements = ctx.elements(args.list("-elements"));
            UPF_TRY(elements);
            auto excluded = ctx.cells(args.list("-exclude_elements"));
            UPF_TRY(excluded);
            if (!elements->pins.empty() || !elements->ports.empty())
                return fail("UPF-003", "connect_supply_set -elements: they must be instances");
            // A domain's own set without elements is for that domain's cells.
            const le::UpfPowerDomainId domain = ctx.root().get_upf_supply_set(*set)->domain;
            const bool whole_domain = !args.has("-elements") && domain.valid();

            std::vector<std::pair<std::string, std::vector<std::string>>> pins;
            for (const std::vector<std::string> &connect : args.lists("-connect"))
            {
                if (connect.size() != 2)
                    return fail("UPF-003", "connect_supply_set -connect: expected a function and power pin types");
                auto types = util::split_tcl_list(connect[1]);
                UPF_TRY(types);
                pins.emplace_back(connect[0], *std::move(types));
            }
            if (pins.empty())
                for (const auto &[function, type] : default_pins)
                    if (std::string_view(function) == "power" || std::string_view(function) == "ground" || find_function(ctx.root(), *set, function))
                        pins.emplace_back(function, std::vector<std::string>{type});
            for (auto &[function, types] : pins)
            {
                const auto id = ctx.function(*set, function);
                UPF_TRY(id);
                auto data = connection(ctx, {.name = ctx.root().get_upf_supply_function(*id)->name, .net = {}, .function = *id, .port = {}});
                UPF_TRY(data);
                data->pg_types = std::move(types);
                data->cells = elements->cells;
                data->excluded_cells = *excluded;
                data->whole_scope = elements->top || (!args.has("-elements") && !whole_domain);
                if (whole_domain)
                    data->domain = domain;
                UPF_TRY(edited(ctx.view().create_upf_supply_connection(*std::move(data))));
            }
            return "";
        }

        // A power switch's supply port, connected to its net.
        Result<le::UpfSupplyPortId> switch_port(Context &ctx, le::UpfPowerSwitchId id, const std::vector<std::string> &port, le::UpfDirection way)
        {
            const std::string name = std::format("{}/{}", ctx.root().get_upf_power_switch(id)->name, port[0]);
            if (ctx.root().get_upf_supply_port_by_name(name).valid())
                return exists("supply port", name);
            le::UpfSupplyPortData data{};
            data.intent = ctx.intent();
            data.name = name;
            data.direction = way;
            data.power_switch = id;
            data.domain = ctx.root().get_upf_power_switch(id)->domain;
            UPF_TRY(ctx.stamp(data));
            const auto made = edited(ctx.view().create_upf_supply_port(std::move(data)));
            UPF_TRY(made);
            if (port.size() == 2)
            {
                auto supply = ctx.supply(port[1]);
                UPF_TRY(supply);
                auto join = connection(ctx, *supply);
                UPF_TRY(join);
                join->to_ports.push_back(*made);
                UPF_TRY(edited(ctx.view().create_upf_supply_connection(*std::move(join))));
            }
            return made;
        }

        Result<std::string> create_power_switch(Context &ctx, const Args &args)
        {
            auto name = ctx.new_name(args.text("name"));
            UPF_TRY(name);
            if (ctx.root().get_upf_power_switch_by_name(*name).valid())
                return exists("power switch", *name);
            le::UpfPowerSwitchData data{};
            data.intent = ctx.intent();
            data.name = *name;
            if (args.has("-domain"))
            {
                const auto domain = ctx.domain(args.text("-domain"));
                UPF_TRY(domain);
                data.domain = *domain;
            }
            if (args.has("-supply_set"))
            {
                auto set = ctx.supply_of(args.text("-supply_set"));
                UPF_TRY(set);
                data.supply_set = *std::move(set);
            }
            auto instances = ctx.cells(args.list("-instances"));
            UPF_TRY(instances);
            data.instances = *std::move(instances);
            UPF_TRY(ctx.stamp(data));
            const auto id = edited(ctx.view().create_upf_power_switch(std::move(data)));
            UPF_TRY(id);

            const auto port_and_net = [](const std::vector<std::string> &value) { return value.size() == 1 || value.size() == 2; };
            le::UpfPowerSwitchChanges ports;
            ports.input_ports.emplace();
            for (const std::vector<std::string> &input : args.lists("-input_supply_port"))
            {
                if (!port_and_net(input))
                    return fail("UPF-003", "create_power_switch -input_supply_port: expected a port and a supply net");
                const auto port = switch_port(ctx, *id, input, le::UpfDirection::IN);
                UPF_TRY(port);
                ports.input_ports->push_back(*port);
            }
            const std::vector<std::string> output = args.list("-output_supply_port");
            if (!port_and_net(output))
                return fail("UPF-003", "create_power_switch -output_supply_port: expected a port and a supply net");
            const auto out = switch_port(ctx, *id, output, le::UpfDirection::OUT);
            UPF_TRY(out);
            ports.output_port = *out;
            UPF_TRY(edited(ctx.view().update_upf_power_switch(*id, std::move(ports))));

            std::vector<std::pair<std::string, double>> delays;
            for (const std::vector<std::string> &delay : args.lists("-ack_delay"))
            {
                // Seconds, unless a unit follows the number.
                static constexpr std::array units{std::pair{"fs", 1e-15}, std::pair{"ps", 1e-12}, std::pair{"ns", 1e-9},
                                                  std::pair{"us", 1e-6},  std::pair{"ms", 1e-3},  std::pair{"s", 1.0}};
                std::string number = delay.size() >= 2 ? delay[1] + (delay.size() == 3 ? delay[2] : "") : "";
                double scale = 1;
                for (const auto &[unit, value] : units)
                    if (number.ends_with(unit))
                    {
                        number.resize(number.size() - std::string_view(unit).size());
                        scale = value;
                        break;
                    }
                const auto value = to_number(number);
                if (delay.size() > 3 || !value || *value < 0)
                    return fail("UPF-003", "create_power_switch -ack_delay: expected a port and a delay");
                delays.emplace_back(delay[0], *value * scale);
            }
            const auto control = [&](const std::vector<std::string> &value, le::UpfControlRole role) -> Result<void>
            {
                le::UpfControlSignalData data{};
                data.power_switch = *id;
                data.role = role;
                data.control_port = value[0];
                if (value.size() >= 2)
                {
                    auto signal = ctx.signal(value[1]);
                    UPF_TRY(signal);
                    data.signal = std::move(signal->name);
                    data.net = std::move(signal->net);
                    data.pin = std::move(signal->pin);
                    data.port = std::move(signal->port);
                }
                if (value.size() == 3)
                    data.expression = value[2];
                for (const auto &[port, delay] : delays)
                    if (port == value[0] && role == le::UpfControlRole::ACKNOWLEDGE)
                        data.delay = delay;
                UPF_TRY(ctx.stamp(data));
                UPF_TRY(edited(ctx.view().create_upf_control_signal(std::move(data))));
                return {};
            };
            for (const std::vector<std::string> &value : args.lists("-control_port"))
            {
                if (!port_and_net(value))
                    return fail("UPF-003", "create_power_switch -control_port: expected a port and a net");
                UPF_TRY(control(value, le::UpfControlRole::SWITCH));
            }
            for (const std::vector<std::string> &value : args.lists("-ack_port"))
            {
                if (!port_and_net(value) && value.size() != 3)
                    return fail("UPF-003", "create_power_switch -ack_port: expected a port, a net and an expression");
                UPF_TRY(control(value, le::UpfControlRole::ACKNOWLEDGE));
            }

            // {name input expression} where the input is connected, {name expression} where none is.
            const auto state = [&](std::string_view option, le::UpfSwitchStateKind kind) -> Result<void>
            {
                const bool with_input = kind == le::UpfSwitchStateKind::ON || kind == le::UpfSwitchStateKind::PARTIAL_ON;
                for (const std::vector<std::string> &value : args.lists(option))
                {
                    if (value.size() != (with_input ? 3u : 2u))
                        return fail("UPF-003", std::format("create_power_switch {}: expected a name, {}an expression", option,
                                                           with_input ? "an input supply port and " : ""));
                    le::UpfSwitchStateData data{};
                    data.power_switch = *id;
                    data.state = value[0];
                    data.kind = kind;
                    data.expression = value.back();
                    if (with_input)
                    {
                        data.input_port = ctx.root().get_upf_supply_port_by_name(std::format("{}/{}", *name, value[1]));
                        if (!std::ranges::contains(ctx.root().get_upf_power_switch(*id)->input_ports, data.input_port))
                            return fail("UPF-011", std::format("power switch {} has no input supply port {}", *name, value[1]));
                    }
                    UPF_TRY(ctx.stamp(data));
                    UPF_TRY(edited(ctx.view().create_upf_switch_state(std::move(data))));
                }
                return {};
            };
            UPF_TRY(state("-on_state", le::UpfSwitchStateKind::ON));
            UPF_TRY(state("-on_partial_state", le::UpfSwitchStateKind::PARTIAL_ON));
            UPF_TRY(state("-off_state", le::UpfSwitchStateKind::OFF));
            UPF_TRY(state("-error_state", le::UpfSwitchStateKind::ERROR));
            return args.text("name");
        }
    }

    void add_supply_commands(Commands &commands)
    {
        commands["create_supply_port"] = {
            .spec = {.options = {{"-domain"}, {"-direction"}}, .positionals = {{"name"}}}, .run = create_supply_port, .run_raw = {}};
        commands["create_supply_net"] = {.spec = {.options = {{"-domain"}, {"-reuse", Type::flag}, {"-resolve"}}, .positionals = {{"name"}}},
                                         .run = create_supply_net,
                                         .run_raw = {}};
        commands["create_supply_set"] = {.spec = {.options = {{.name = "-function", .type = Type::list, .repeatable = true},
                                                              {"-reference_gnd"},
                                                              {"-update", Type::flag}},
                                                  .positionals = {{"name"}}},
                                         .run = create_supply_set,
                                         .run_raw = {}};
        commands["associate_supply_set"] = {
            .spec = {.options = {{.name = "-handle", .required = true}}, .positionals = {{"supply_set"}}}, .run = associate_supply_set, .run_raw = {}};
        commands["connect_supply_net"] = {.spec = {.options = {{.name = "-ports", .type = Type::list, .repeatable = true},
                                                               {.name = "-pins", .type = Type::list, .repeatable = true},
                                                               {.name = "-pg_type", .type = Type::list, .repeatable = true},
                                                               {"-cells", Type::list},
                                                               {"-domain"},
                                                               {"-rail_connection"},
                                                               {.name = "-vct", .unused = true}},
                                                   .positionals = {{"net"}}},
                                          .run = connect_supply_net,
                                          .run_raw = {}};
        commands["connect_supply_set"] = {.spec = {.options = {{.name = "-connect", .type = Type::list, .repeatable = true},
                                                               {"-elements", Type::list},
                                                               {"-exclude_elements", Type::list},
                                                               {.name = "-transitive", .type = Type::boolean, .unused = true}},
                                                   .positionals = {{"supply_set"}}},
                                          .run = connect_supply_set,
                                          .run_raw = {}};
        commands["create_power_switch"] = {.spec = {.options = {{.name = "-output_supply_port", .type = Type::list, .required = true},
                                                                {.name = "-input_supply_port", .type = Type::list, .repeatable = true, .required = true},
                                                                {.name = "-control_port", .type = Type::list, .repeatable = true},
                                                                {.name = "-on_state", .type = Type::list, .repeatable = true},
                                                                {.name = "-off_state", .type = Type::list, .repeatable = true},
                                                                {.name = "-on_partial_state", .type = Type::list, .repeatable = true},
                                                                {.name = "-error_state", .type = Type::list, .repeatable = true},
                                                                {.name = "-ack_port", .type = Type::list, .repeatable = true},
                                                                {.name = "-ack_delay", .type = Type::list, .repeatable = true},
                                                                {"-supply_set"},
                                                                {"-domain"},
                                                                {"-instances", Type::list},
                                                                {.name = "-switch_type", .unused = true}},
                                                    .positionals = {{"name"}}},
                                           .run = create_power_switch,
                                           .run_raw = {}};
    }
}
