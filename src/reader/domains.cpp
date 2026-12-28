// Power domains.

#include "reader/context.hpp"
#include "reader/supplies.hpp"

#include <format>

namespace upf::reader
{
    namespace
    {
        template <class T>
        std::vector<T> joined(std::vector<T> first, const std::vector<T> &second)
        {
            first.insert(first.end(), second.begin(), second.end());
            return first;
        }

        Result<std::string> create_power_domain(Context &ctx, const Args &args)
        {
            std::string scope;
            if (args.has("-scope"))
                scope = args.text("-scope") + "/";
            auto name = ctx.new_name(scope + args.text("name"));
            UPF_TRY(name);
            // Elements are named from the domain's own scope.
            std::vector<std::string> given = args.list("-elements");
            for (std::string &element : given)
                if (!element.starts_with('/'))
                    element = scope + element;
            const le::UpfPowerDomainId existing = ctx.root().get_upf_power_domain_by_name(*name);
            const bool update = args.flag("-update");
            if (!update && existing.valid())
                return exists("power domain", *name);
            if (update && !existing.valid())
                return fail("UPF-011", std::format("create_power_domain -update: there is no power domain {}", *name));
            // UPF 1.0: a domain made without elements is its whole scope.
            if (args.flag("-include_scope") || (!update && !args.has("-elements")))
                given.insert(given.begin(), scope + ".");
            auto elements = ctx.elements(given);
            UPF_TRY(elements);
            std::vector<std::string> out = args.list("-exclude_elements");
            for (std::string &element : out)
                if (!element.starts_with('/'))
                    element = scope + element;
            auto excluded = ctx.elements(out);
            UPF_TRY(excluded);

            // Supplies its cells may use, checked as names of supply sets.
            std::vector<std::string> available;
            std::vector<std::pair<std::string, std::string>> handles;
            for (const std::vector<std::string> &supply : args.lists("-supply"))
            {
                if (supply.empty() || supply.size() > 2)
                    return fail("UPF-003", "create_power_domain -supply: expected a handle and a supply set");
                if (supply[0].starts_with("extra_supplies_"))
                {
                    if (supply.size() == 2)
                    {
                        auto set = ctx.supply_of(supply[1]);
                        UPF_TRY(set);
                        available.push_back(*std::move(set));
                    }
                    continue;
                }
                handles.emplace_back(supply[0], supply.size() == 2 ? supply[1] : "");
            }
            for (const std::string &supply : args.list("-available_supplies"))
            {
                auto set = ctx.supply_of(supply);
                UPF_TRY(set);
                available.push_back(*std::move(set));
            }

            le::UpfPowerDomainId id = existing;
            if (update)
            {
                const le::UpfPowerDomainData &old = *ctx.root().get_upf_power_domain(existing);
                le::UpfPowerDomainChanges changes;
                changes.includes_top = old.includes_top || elements->top;
                changes.elements = joined(old.elements, elements->names);
                changes.cells = joined(old.cells, elements->cells);
                changes.pins = joined(old.pins, elements->pins);
                changes.ports = joined(old.ports, elements->ports);
                changes.excluded_elements = joined(old.excluded_elements, excluded->names);
                changes.excluded_cells = joined(old.excluded_cells, excluded->cells);
                changes.excluded_pins = joined(old.excluded_pins, excluded->pins);
                changes.excluded_ports = joined(old.excluded_ports, excluded->ports);
                changes.available_supplies = joined(old.available_supplies, available);
                changes.atomic = old.atomic || args.flag("-atomic");
                changes.source = ctx.changed_at(old.source);
                UPF_TRY(edited(ctx.view().update_upf_power_domain(existing, std::move(changes))));
            }
            else
            {
                le::UpfPowerDomainData data{};
                data.intent = ctx.intent();
                data.name = *name;
                data.includes_top = elements->top;
                data.elements = std::move(elements->names);
                data.cells = std::move(elements->cells);
                data.pins = std::move(elements->pins);
                data.ports = std::move(elements->ports);
                data.excluded_elements = std::move(excluded->names);
                data.excluded_cells = std::move(excluded->cells);
                data.excluded_pins = std::move(excluded->pins);
                data.excluded_ports = std::move(excluded->ports);
                data.available_supplies = std::move(available);
                data.atomic = args.flag("-atomic");
                UPF_TRY(ctx.stamp(data));
                auto made = edited(ctx.view().create_upf_power_domain(std::move(data)));
                UPF_TRY(made);
                id = *made;
                // Every domain has a primary supply, given or not.
                UPF_TRY(domain_supply_set(ctx, id, "primary"));
            }
            for (const auto &[handle, set] : handles)
            {
                auto own = domain_supply_set(ctx, id, handle);
                UPF_TRY(own);
                if (set.empty())
                    continue;
                auto other = ctx.supply_set(set);
                UPF_TRY(other);
                UPF_TRY(associate(ctx, *own, *other));
            }
            return args.text("name");
        }

        Result<std::string> set_domain_supply_net(Context &ctx, const Args &args)
        {
            const auto domain = ctx.domain(args.text("domain"));
            UPF_TRY(domain);
            auto primary = domain_supply_set(ctx, *domain, "primary");
            UPF_TRY(primary);
            for (const auto &[option, function] : {std::pair{"-primary_power_net", "power"}, std::pair{"-primary_ground_net", "ground"}})
                if (args.has(option))
                    UPF_TRY(set_function(ctx, *primary, function, args.text(option)));
            return "";
        }
    }

    void add_domain_commands(Commands &commands)
    {
        commands["create_power_domain"] = {
            .spec = {.options = {{"-elements", Type::list},
                                 {"-exclude_elements", Type::list},
                                 {"-include_scope", Type::flag},
                                 {"-scope"},
                                 {.name = "-supply", .type = Type::list, .repeatable = true},
                                 {"-available_supplies", Type::list},
                                 {"-atomic", Type::flag},
                                 {"-update", Type::flag},
                                 {.name = "-subdomains", .type = Type::list, .unused = true},
                                 {.name = "-define_func_type", .type = Type::list, .repeatable = true, .unused = true},
                                 {.name = "-simulation_only", .type = Type::flag, .unused = true}},
                     .positionals = {{"name"}}},
            .run = create_power_domain,
            .run_raw = {}};
        commands["set_domain_supply_net"] = {
            .spec = {.options = {{.name = "-primary_power_net", .required = true}, {.name = "-primary_ground_net", .required = true}},
                     .positionals = {{"domain"}}},
            .run = set_domain_supply_net,
            .run_raw = {}};
    }
}
