#include "reader/context.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>

namespace upf::reader
{
    namespace
    {
        std::string join(std::string_view scope, std::string_view name)
        {
            return scope.empty() ? std::string(name) : std::format("{}/{}", scope, name);
        }

        // `d[7:4]` as its bits; the name itself when it isn't a range.
        std::vector<std::string> bits(const std::string &name)
        {
            const std::size_t open = name.rfind('['), colon = name.rfind(':');
            if (open == std::string::npos || colon == std::string::npos || colon < open || !name.ends_with(']'))
                return {name};
            int from = 0, to = 0;
            const char *text = name.data();
            const auto a = std::from_chars(text + open + 1, text + colon, from);
            const auto b = std::from_chars(text + colon + 1, text + name.size() - 1, to);
            constexpr int widest = 1 << 20;
            if (a.ec != std::errc{} || a.ptr != text + colon || b.ec != std::errc{} || b.ptr != text + name.size() - 1 || from < 0 || to < 0 ||
                std::max(from, to) > widest)
                return {name};
            std::vector<std::string> out;
            for (int i = from;; i += from < to ? 1 : -1)
            {
                out.push_back(std::format("{}[{}]", name.substr(0, open), i));
                if (i == to)
                    break;
            }
            return out;
        }

        constexpr std::array predefined_functions{"power", "ground", "nwell", "pwell", "deepnwell", "deeppwell"};
        constexpr std::array predefined_handles{"primary", "default_isolation", "default_retention"};
    }

    std::unexpected<Error> exists(std::string_view what, const std::string &name)
    {
        return fail("UPF-012", std::format("there is already a {} {}", what, name));
    }

    Result<int> Context::sequence()
    {
        if (!sequence_)
        {
            le::UpfPowerIntentChanges changes;
            changes.last_sequence = data().last_sequence + 1;
            const int next = *changes.last_sequence;
            UPF_TRY(edited(view_.update_upf_power_intent(intent_, std::move(changes))));
            sequence_ = next;
        }
        return *sequence_;
    }

    std::string Context::full(std::string_view name) const
    {
        const le::UpfPowerIntentData &intent = data();
        std::string scope = intent.current_scope;
        if (name.starts_with('/'))
        {
            scope = intent.root_scope;
            name.remove_prefix(1);
        }
        while (name.ends_with('/') || name.ends_with("/."))
            name.remove_suffix(1);
        while (name.starts_with("./") || name.starts_with('/'))
            name.remove_prefix(name.starts_with('/') ? 1 : 2);
        if (name.empty() || name == ".")
            return scope;
        std::string path;
        for (const char c : name)
            if (c != '/' || !path.ends_with('/'))
                path += c;
        return join(scope, path);
    }

    std::string Context::relative(const std::string &full) const
    {
        const auto below = [&](const std::string &scope) -> std::optional<std::string>
        {
            if (scope.empty())
                return full;
            if (full == scope)
                return ".";
            if (full.starts_with(scope + "/"))
                return full.substr(scope.size() + 1);
            return std::nullopt;
        };
        if (auto name = below(data().current_scope))
            return *name;
        return "/" + below(data().root_scope).value_or(full);
    }

    Result<std::string> Context::new_name(const std::string &name) const
    {
        if (name.empty() || name.ends_with('/') || name.find_first_of(" \t\n{}") != std::string::npos)
            return fail("UPF-003", std::format("'{}' isn't a name", name));
        const std::string whole = full(name);
        const std::size_t slash = whole.rfind('/');
        if (slash != std::string::npos)
            if (const std::string scope = whole.substr(0, slash); scope != data().current_scope && !level(scope))
                return fail("UPF-010", std::format("there is no instance {} for {} to be in", scope, name));
        return whole;
    }

    bool Context::walk(const Level &level, const std::vector<std::string> &parts, std::size_t first,
                       const std::function<bool(const Level &, const std::string &)> &found) const
    {
        std::string slashes, dots;
        for (std::size_t end = first + 1; end <= parts.size(); ++end)
        {
            slashes += (end == first + 1 ? "" : "/") + parts[end - 1];
            dots += (end == first + 1 ? "" : ".") + parts[end - 1];
            for (const std::string *name : {&slashes, &dots})
            {
                if (name == &dots && dots == slashes)
                    continue;
                if (end == parts.size())
                {
                    if (found(level, *name))
                        return true;
                    continue;
                }
                const le::InstanceId instance = level.schematic.valid() ? root().get_instance_by_name(level.schematic, *name) : le::InstanceId{};
                if (!instance.valid())
                    continue;
                Level next{.schematic = root().get_design_schematic(root().get_instance(instance)->reference_design),
                           .instance = instance,
                           .outside = level.inside,
                           .inside = level.inside};
                next.inside.path.push_back(instance);
                if (walk(next, parts, end, found))
                    return true;
            }
        }
        return false;
    }

    bool Context::walk(const std::string &full, const std::function<bool(const Level &, const std::string &)> &found) const
    {
        // Tcl keeps the backslash of an escaped name written in braces.
        std::vector<std::string> parts(1);
        for (const char c : full)
        {
            if (c == '/')
                parts.emplace_back();
            else if (c != '\\')
                parts.back() += c;
        }
        const Level top{.schematic = root().get_design_schematic(data().design), .instance = {}, .outside = {}, .inside = {}};
        return walk(top, parts, 0, found);
    }

    std::optional<Level> Context::level(const std::string &full) const
    {
        if (full.empty())
            return Level{.schematic = root().get_design_schematic(data().design), .instance = {}, .outside = {}, .inside = {}};
        std::optional<Level> out;
        walk(full,
             [&](const Level &level, const std::string &name)
             {
                 const le::InstanceId instance = level.schematic.valid() ? root().get_instance_by_name(level.schematic, name) : le::InstanceId{};
                 if (!instance.valid())
                     return false;
                 out = Level{.schematic = root().get_design_schematic(root().get_instance(instance)->reference_design),
                             .instance = instance,
                             .outside = level.inside,
                             .inside = level.inside};
                 out->inside.path.push_back(instance);
                 return true;
             });
        return out;
    }

    bool Context::add_element(const std::string &full, Elements &out) const
    {
        if (full.empty())
        {
            out.top = true;
            return true;
        }
        if (const auto cell = level(full))
        {
            out.cells.push_back({cell->instance, cell->outside});
            return true;
        }
        return walk(full,
                    [&](const Level &level, const std::string &name)
                    {
                        const auto is_bit = [&](const std::string &object) { return object.size() > name.size() && object.starts_with(name) && object[name.size()] == '['; };
                        const std::size_t before = out.pins.size() + out.ports.size();
                        if (level.instance.valid())
                        {
                            if (const auto pin = root().get_pin_by_name(level.instance, name); pin.valid())
                                out.pins.push_back({pin, level.outside});
                            else
                                for (const le::PinId bit : root().get_instance_pins(level.instance))
                                    if (is_bit(root().get_pin(bit)->name))
                                        out.pins.push_back({bit, level.outside});
                        }
                        if (out.pins.size() + out.ports.size() == before && level.schematic.valid())
                        {
                            if (const auto port = root().get_port_by_name(level.schematic, name); port.valid())
                                out.ports.push_back({port, level.inside});
                            else if (root().get_port_bus_by_name(level.schematic, name).valid())
                                for (const le::PortId bit : root().get_schematic_ports(level.schematic))
                                    if (is_bit(root().get_port(bit)->name))
                                        out.ports.push_back({bit, level.inside});
                        }
                        return out.pins.size() + out.ports.size() > before;
                    });
    }

    Result<Elements> Context::elements(const std::vector<std::string> &names) const
    {
        Elements out;
        for (const std::string &name : names)
            for (const std::string &bit : bits(name))
            {
                const std::string whole = full(bit);
                if (!add_element(whole, out) && !root().get_upf_logic_port_by_name(whole).valid())
                    return fail("UPF-010", std::format("the design has no instance, pin or port {}", whole));
                out.names.push_back(whole);
            }
        return out;
    }

    Result<std::vector<Occ<le::InstanceId>>> Context::cells(const std::vector<std::string> &names) const
    {
        std::vector<Occ<le::InstanceId>> out;
        for (const std::string &name : names)
        {
            const auto cell = level(full(name));
            if (!cell || !cell->instance.valid())
                return fail("UPF-010", std::format("the design has no instance {}", full(name)));
            out.push_back({cell->instance, cell->outside});
        }
        return out;
    }

    Result<Signal> Context::signal(const std::string &name) const
    {
        Signal out{.name = full(name), .net = {}, .pin = {}, .port = {}};
        const bool found = walk(out.name,
                                [&](const Level &level, const std::string &last)
                                {
                                    // A leaf cell's module can be an empty one: a name in it is its pin.
                                    const bool leaf = level.instance.valid() && level.schematic.valid() && root().get_schematic_instances(level.schematic).empty();
                                    if (level.schematic.valid() && !leaf)
                                        if (const auto net = root().get_net_by_name(level.schematic, last); net.valid())
                                        {
                                            out.net = {net, level.inside};
                                            return true;
                                        }
                                    if (level.instance.valid())
                                        if (const auto pin = root().get_pin_by_name(level.instance, last); pin.valid())
                                        {
                                            out.pin = {pin, level.outside};
                                            return true;
                                        }
                                    if (level.schematic.valid() && !leaf)
                                        if (const auto port = root().get_port_by_name(level.schematic, last); port.valid())
                                        {
                                            out.port = {port, level.inside};
                                            return true;
                                        }
                                    return false;
                                });
        if (!found && !root().get_upf_logic_net_by_name(out.name).valid() && !root().get_upf_logic_port_by_name(out.name).valid())
            return fail("UPF-010", std::format("there is no net, pin or port {}", out.name));
        return out;
    }

    Result<le::UpfPowerDomainId> Context::domain(const std::string &name) const
    {
        const auto id = root().get_upf_power_domain_by_name(full(name));
        if (!id.valid())
            return fail("UPF-011", std::format("there is no power domain {}", full(name)));
        return id;
    }

    Result<le::UpfSupplySetId> Context::supply_set_at(const std::string &full)
    {
        if (const auto id = root().get_upf_supply_set_by_name(full); id.valid())
            return id;
        const std::size_t dot = full.rfind('.');
        if (dot != std::string::npos)
        {
            const auto domain = root().get_upf_power_domain_by_name(full.substr(0, dot));
            const std::string handle = full.substr(dot + 1);
            if (domain.valid() && std::ranges::contains(predefined_handles, handle))
            {
                le::UpfSupplySetData data{};
                data.domain = domain;
                data.name = full;
                data.handle = handle;
                UPF_TRY(stamp(data));
                return edited(view_.create_upf_supply_set(std::move(data)));
            }
        }
        return fail("UPF-011", std::format("there is no supply set {}", full));
    }

    Result<le::UpfSupplySetId> Context::supply_set(const std::string &name) { return supply_set_at(full(name)); }

    Result<le::UpfSupplyFunctionId> Context::function(le::UpfSupplySetId set, const std::string &function)
    {
        const std::string name = std::format("{}.{}", root().get_upf_supply_set(set)->name, function);
        if (const auto id = root().get_upf_supply_function_by_name(name); id.valid())
            return id;
        le::UpfSupplyFunctionData data{};
        data.supply_set = set;
        data.name = name;
        data.function = function;
        UPF_TRY(stamp(data));
        return edited(view_.create_upf_supply_function(std::move(data)));
    }

    std::optional<SupplyRef> Context::supply_at(const std::string &full, bool port_first)
    {
        SupplyRef out{.name = full, .net = root().get_upf_supply_net_by_name(full), .function = {}, .port = root().get_upf_supply_port_by_name(full)};
        if (out.net.valid() && out.port.valid())
        {
            if (port_first)
                out.net = {};
            else
                out.port = {};
        }
        if (out.net.valid() || out.port.valid())
            return out;
        out.function = root().get_upf_supply_function_by_name(full);
        if (out.function.valid())
            return out;
        // A set's standard functions are there without being given.
        const std::size_t dot = full.rfind('.');
        if (dot == std::string::npos || !std::ranges::contains(predefined_functions, full.substr(dot + 1)))
            return std::nullopt;
        const auto set = supply_set_at(full.substr(0, dot));
        const auto made = set ? function(*set, full.substr(dot + 1)) : Result<le::UpfSupplyFunctionId>(std::unexpected(set.error()));
        if (!made)
            return std::nullopt;
        out.function = *made;
        return out;
    }

    Result<SupplyRef> Context::supply(const std::string &name, bool port_first)
    {
        auto found = supply_at(full(name), port_first);
        if (!found)
            return fail("UPF-011", std::format("there is no supply net, supply port or supply set function {}", full(name)));
        return *std::move(found);
    }

    Result<std::string> Context::supply_of(const std::string &name)
    {
        const std::string whole = full(name);
        if (root().get_upf_power_domain_by_name(whole).valid())
            return whole;
        UPF_TRY(supply_set_at(whole));
        return whole;
    }
}
