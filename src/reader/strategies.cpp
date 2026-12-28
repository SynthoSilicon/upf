// Isolation, level shifter and retention strategies.

#include "reader/context.hpp"

#include "upf/util/tcl_list.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <tuple>

namespace upf::reader
{
    namespace
    {
        Result<std::optional<le::UpfBoundary>> boundary(std::string_view command, const std::string &text)
        {
            const std::string word = lower(text);
            if (word.empty())
                return std::nullopt;
            if (word == "inputs")
                return le::UpfBoundary::INPUTS;
            if (word == "outputs")
                return le::UpfBoundary::OUTPUTS;
            if (word == "both")
                return le::UpfBoundary::BOTH;
            return fail("UPF-003", std::format("{} -applies_to: '{}' isn't inputs, outputs or both", command, text));
        }

        Result<le::UpfSense> sense(std::string_view command, const std::string &text)
        {
            const std::string word = lower(text);
            if (word.empty() || word == "high")
                return le::UpfSense::HIGH;
            if (word == "low")
                return le::UpfSense::LOW;
            if (word == "posedge")
                return le::UpfSense::POSEDGE;
            if (word == "negedge")
                return le::UpfSense::NEGEDGE;
            return fail("UPF-003", std::format("{}: '{}' isn't high, low, posedge or negedge", command, text));
        }

        template <class T>
        void append(std::vector<T> &to, const std::vector<T> &more)
        {
            to.insert(to.end(), more.begin(), more.end());
        }

        // Adds the objects an option names to a strategy's lists.
        Result<void> add_elements(Context &ctx, const Args &args, std::string_view option, std::vector<std::string> &names,
                                  std::vector<Occ<le::InstanceId>> &cells, std::vector<Occ<le::PinId>> &pins, std::vector<Occ<le::PortId>> &ports)
        {
            auto elements = ctx.elements(args.list(option));
            UPF_TRY(elements);
            append(names, elements->names);
            append(cells, elements->cells);
            append(pins, elements->pins);
            append(ports, elements->ports);
            return {};
        }

        // Cells already in the design: {instance ?port?} each.
        Result<std::vector<Occ<le::InstanceId>>> instances(Context &ctx, const Args &args)
        {
            std::vector<std::string> names;
            for (const std::string &item : args.list("-instance"))
            {
                auto words = util::split_tcl_list(item);
                UPF_TRY(words);
                if (words->empty() || words->size() > 2)
                    return fail("UPF-003", std::format("-instance: '{}' isn't an instance and a port", item));
                names.push_back(std::move(words->front()));
            }
            return ctx.cells(names);
        }

        Result<std::vector<std::string>> supplies(Context &ctx, const std::vector<std::string> &names)
        {
            std::vector<std::string> out;
            for (const std::string &name : names)
            {
                auto supply = ctx.supply_of(name);
                UPF_TRY(supply);
                out.push_back(*std::move(supply));
            }
            return out;
        }

        // `out` is a new strategy's data or the changes to one: only what the
        // command gives is set. This is what isolation and level shifters share.
        template <class Out>
        Result<void> fill_placement(Context &ctx, const Args &args, Out &out, std::string_view command)
        {
            const auto applies = boundary(command, args.text("-applies_to"));
            UPF_TRY(applies);
            if (*applies)
                out.applies_to = **applies;
            for (const auto &[option, field] : {std::pair{"-source", &out.source_supply}, std::pair{"-sink", &out.sink_supply}})
                if (args.has(option))
                {
                    auto supply = ctx.supply_of(args.text(option));
                    UPF_TRY(supply);
                    *field = *std::move(supply);
                }
            if (args.has("-location"))
            {
                const std::string location = lower(args.text("-location"));
                static constexpr std::array known{"self", "other", "parent", "sibling", "fanin", "fanout", "faninout", "automatic"};
                if (!std::ranges::contains(known, location))
                    return fail("UPF-003", std::format("{} -location: '{}' isn't self, other, parent, sibling, fanin, fanout, faninout or automatic", command,
                                                       args.text("-location")));
                out.location = location;
            }
            if (args.has("-name_prefix"))
                out.name_prefix = args.text("-name_prefix");
            if (args.has("-name_suffix"))
                out.name_suffix = args.text("-name_suffix");
            return {};
        }

        // A supply net's full name, for the strategies' UPF 1.0 options.
        template <class Field>
        Result<void> fill_net(Context &ctx, const Args &args, std::string_view option, Field &field)
        {
            if (!args.has(option))
                return {};
            auto net = ctx.supply(args.text(option));
            UPF_TRY(net);
            field = std::move(net->name);
            return {};
        }

        // Adds a control signal to a strategy: `owner` sets which.
        template <class Owner>
        Result<void> add_control(Context &ctx, const std::string &name, le::UpfSense active, le::UpfControlRole role, const Owner &owner)
        {
            auto signal = ctx.signal(name);
            UPF_TRY(signal);
            le::UpfControlSignalData data{};
            owner(data);
            data.role = role;
            data.sense = active;
            data.signal = std::move(signal->name);
            data.net = std::move(signal->net);
            data.pin = std::move(signal->pin);
            data.port = std::move(signal->port);
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_control_signal(std::move(data))));
            return {};
        }

        struct Named
        {
            le::UpfPowerDomainId domain;
            std::string name; // DOMAIN.STRATEGY
        };

        Result<Named> strategy_name(Context &ctx, const Args &args)
        {
            const std::string strategy = args.text("strategy");
            if (strategy.empty() || strategy.find_first_of("/. \t{}") != std::string::npos)
                return fail("UPF-003", std::format("'{}' isn't a name for a strategy", strategy));
            const auto domain = ctx.domain(args.text("-domain"));
            UPF_TRY(domain);
            return Named{.domain = *domain, .name = std::format("{}.{}", ctx.root().get_upf_power_domain(*domain)->name, strategy)};
        }

        // Makes or updates a strategy. `fill` sets the fields of its data or
        // changes; its lists of elements start as `Data` has them.
        template <class Data, class Changes, class Id, class Fill, class Create, class Update>
        Result<Id> put_strategy(Context &ctx, const Args &args, std::string_view what, const Named &named, Id existing, const Data *old, const Fill &fill,
                                const Create &create, const Update &update)
        {
            const bool updating = args.flag("-update");
            if (existing.valid() && !updating)
                return exists(what, named.name);
            if (!existing.valid() && updating)
                return fail("UPF-011", std::format("-update: there is no {} {}", what, named.name));
            Data lists{};
            if (old)
                lists = *old;
            UPF_TRY(add_elements(ctx, args, "-elements", lists.elements, lists.cells, lists.pins, lists.ports));
            UPF_TRY(add_elements(ctx, args, "-exclude_elements", lists.excluded_elements, lists.excluded_cells, lists.excluded_pins,
                                 lists.excluded_ports));
            auto cells = instances(ctx, args);
            UPF_TRY(cells);
            append(lists.instances, *cells);
            const auto set_lists = [&](auto &out)
            {
                out.whole_domain = args.has("-elements") ? false : old ? lists.whole_domain : true;
                out.elements = std::move(lists.elements);
                out.cells = std::move(lists.cells);
                out.pins = std::move(lists.pins);
                out.ports = std::move(lists.ports);
                out.excluded_elements = std::move(lists.excluded_elements);
                out.excluded_cells = std::move(lists.excluded_cells);
                out.excluded_pins = std::move(lists.excluded_pins);
                out.excluded_ports = std::move(lists.excluded_ports);
                out.instances = std::move(lists.instances);
            };
            if (existing.valid())
            {
                Changes changes;
                set_lists(changes);
                UPF_TRY(fill(changes));
                changes.source = ctx.changed_at(old->source);
                UPF_TRY(edited(update(existing, std::move(changes))));
                return existing;
            }
            Data data{};
            data.domain = named.domain;
            data.name = named.name;
            data.strategy = args.text("strategy");
            set_lists(data);
            UPF_TRY(fill(data));
            UPF_TRY(ctx.stamp(data));
            return edited(create(std::move(data)));
        }

        // Adds isolation signals with their senses, one for all or one each.
        Result<void> add_isolation_signals(Context &ctx, const Args &args, le::UpfIsolationId id, std::string_view command)
        {
            const std::vector<std::string> signals = args.list("-isolation_signal"), senses = args.list("-isolation_sense");
            if (!senses.empty() && senses.size() != 1 && senses.size() != signals.size())
                return fail("UPF-003", std::format("{}: {} isolation signals, but {} senses", command, signals.size(), senses.size()));
            if (!signals.empty() && !ctx.root().get_upf_isolation_controls(id).empty())
                return fail("UPF-012", std::format("{} already has an isolation signal", ctx.root().get_upf_isolation(id)->name));
            for (std::size_t i = 0; i < signals.size(); ++i)
            {
                const auto active = sense(command, senses.empty() ? "" : senses[senses.size() == 1 ? 0 : i]);
                UPF_TRY(active);
                UPF_TRY(add_control(ctx, signals[i], *active, le::UpfControlRole::ISOLATE, [&](auto &data) { data.isolation = id; }));
            }
            return {};
        }

        Result<std::string> set_isolation(Context &ctx, const Args &args)
        {
            const auto named = strategy_name(ctx, args);
            UPF_TRY(named);
            const auto existing = ctx.root().get_upf_isolation_by_name(named->name);
            const auto fill = [&](auto &out) -> Result<void>
            {
                UPF_TRY(fill_placement(ctx, args, out, "set_isolation"));
                if (args.has("-no_isolation"))
                    out.no_isolation = true;
                if (args.has("-force_isolation"))
                    out.force_isolation = true;
                if (args.has("-diff_supply_only"))
                    out.diff_supply_only = args.flag("-diff_supply_only");
                if (args.has("-clamp_value"))
                    out.clamp_values = args.list("-clamp_value");
                if (const auto option = args.first_of({"-isolation_supply", "-isolation_supply_set"}); !option.empty())
                {
                    auto sets = supplies(ctx, args.list(option));
                    UPF_TRY(sets);
                    out.isolation_supplies = *std::move(sets);
                }
                UPF_TRY(fill_net(ctx, args, "-isolation_power_net", out.power_net));
                UPF_TRY(fill_net(ctx, args, "-isolation_ground_net", out.ground_net));
                return {};
            };
            const auto id = put_strategy<le::UpfIsolationData, le::UpfIsolationChanges>(
                ctx, args, "isolation strategy", *named, existing, ctx.root().get_upf_isolation(existing), fill,
                [&](le::UpfIsolationData data) { return ctx.view().create_upf_isolation(std::move(data)); },
                [&](le::UpfIsolationId at, le::UpfIsolationChanges changes) { return ctx.view().update_upf_isolation(at, std::move(changes)); });
            UPF_TRY(id);
            UPF_TRY(add_isolation_signals(ctx, args, *id, "set_isolation"));
            return args.text("strategy");
        }

        Result<std::string> set_isolation_control(Context &ctx, const Args &args)
        {
            const auto named = strategy_name(ctx, args);
            UPF_TRY(named);
            const auto id = ctx.root().get_upf_isolation_by_name(named->name);
            if (!id.valid())
                return fail("UPF-011", std::format("there is no isolation strategy {}", named->name));
            if (args.has("-location"))
            {
                le::UpfIsolationChanges changes;
                UPF_TRY(fill_placement(ctx, args, changes, "set_isolation_control"));
                changes.source = ctx.changed_at(ctx.root().get_upf_isolation(id)->source);
                UPF_TRY(edited(ctx.view().update_upf_isolation(id, std::move(changes))));
            }
            UPF_TRY(add_isolation_signals(ctx, args, id, "set_isolation_control"));
            return "";
        }

        Result<std::string> set_level_shifter(Context &ctx, const Args &args)
        {
            const auto named = strategy_name(ctx, args);
            UPF_TRY(named);
            const auto existing = ctx.root().get_upf_level_shifter_by_name(named->name);
            const auto fill = [&](auto &out) -> Result<void>
            {
                UPF_TRY(fill_placement(ctx, args, out, "set_level_shifter"));
                if (args.has("-no_shift"))
                    out.no_shift = true;
                if (args.has("-force_shift"))
                    out.force_shift = true;
                if (args.has("-rule"))
                {
                    const auto rule = le::upf_shift_rule_from_string([&] {
                        std::string text = args.text("-rule");
                        std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
                        return text;
                    }());
                    if (!rule)
                        return fail("UPF-003", std::format("set_level_shifter -rule: '{}' isn't low_to_high, high_to_low or both", args.text("-rule")));
                    out.rule = *rule;
                }
                if (args.has("-threshold"))
                {
                    const auto threshold = to_number(args.text("-threshold"));
                    if (!threshold || *threshold < 0)
                        return fail("UPF-003", std::format("set_level_shifter -threshold: '{}' isn't a voltage", args.text("-threshold")));
                    out.threshold = *threshold;
                }
                for (const auto &[option, old_option, field] : {std::tuple{"-input_supply", "-input_supply_set", &out.input_supply},
                                                                std::tuple{"-output_supply", "-output_supply_set", &out.output_supply},
                                                                std::tuple{"-internal_supply", "-internal_supply_set", &out.internal_supply}})
                    if (const auto given = args.first_of({option, old_option}); !given.empty())
                    {
                        auto supply = ctx.supply_of(args.text(given));
                        UPF_TRY(supply);
                        *field = *std::move(supply);
                    }
                return {};
            };
            UPF_TRY((put_strategy<le::UpfLevelShifterData, le::UpfLevelShifterChanges>(
                ctx, args, "level shifter strategy", *named, existing, ctx.root().get_upf_level_shifter(existing), fill,
                [&](le::UpfLevelShifterData data) { return ctx.view().create_upf_level_shifter(std::move(data)); },
                [&](le::UpfLevelShifterId at, le::UpfLevelShifterChanges changes) { return ctx.view().update_upf_level_shifter(at, std::move(changes)); })));
            return args.text("strategy");
        }

        // -save_signal and -restore_signal: {signal ?sense?} each.
        Result<void> add_retention_signals(Context &ctx, const Args &args, le::UpfRetentionId id, std::string_view command)
        {
            for (const auto &[option, role] : {std::pair{"-save_signal", le::UpfControlRole::SAVE}, std::pair{"-restore_signal", le::UpfControlRole::RESTORE}})
            {
                if (!args.has(option))
                    continue;
                const std::vector<std::string> value = args.list(option);
                if (value.empty() || value.size() > 2)
                    return fail("UPF-003", std::format("{} {}: expected a signal and its sense", command, option));
                for (const le::UpfControlSignalId control : ctx.root().get_upf_retention_controls(id))
                    if (ctx.root().get_upf_control_signal(control)->role == role)
                        return fail("UPF-012", std::format("{} already has a {} signal", ctx.root().get_upf_retention(id)->name,
                                                           role == le::UpfControlRole::SAVE ? "save" : "restore"));
                const auto active = sense(command, value.size() == 2 ? value[1] : "");
                UPF_TRY(active);
                UPF_TRY(add_control(ctx, value[0], *active, role, [&](auto &data) { data.retention = id; }));
            }
            return {};
        }

        Result<std::string> set_retention(Context &ctx, const Args &args)
        {
            const auto named = strategy_name(ctx, args);
            UPF_TRY(named);
            const auto existing = ctx.root().get_upf_retention_by_name(named->name);
            const auto fill = [&](auto &out) -> Result<void>
            {
                if (args.has("-no_retention"))
                    out.no_retention = true;
                if (args.has("-use_retention_as_primary"))
                    out.use_retention_as_primary = true;
                if (const auto option = args.first_of({"-retention_supply", "-retention_supply_set"}); !option.empty())
                {
                    auto supply = ctx.supply_of(args.text(option));
                    UPF_TRY(supply);
                    out.retention_supply = *std::move(supply);
                }
                UPF_TRY(fill_net(ctx, args, "-retention_power_net", out.power_net));
                UPF_TRY(fill_net(ctx, args, "-retention_ground_net", out.ground_net));
                if (args.has("-save_condition"))
                    out.save_condition = args.text("-save_condition");
                if (args.has("-restore_condition"))
                    out.restore_condition = args.text("-restore_condition");
                if (args.has("-retention_condition"))
                    out.retention_condition = args.text("-retention_condition");
                return {};
            };
            const auto id = put_strategy<le::UpfRetentionData, le::UpfRetentionChanges>(
                ctx, args, "retention strategy", *named, existing, ctx.root().get_upf_retention(existing), fill,
                [&](le::UpfRetentionData data) { return ctx.view().create_upf_retention(std::move(data)); },
                [&](le::UpfRetentionId at, le::UpfRetentionChanges changes) { return ctx.view().update_upf_retention(at, std::move(changes)); });
            UPF_TRY(id);
            UPF_TRY(add_retention_signals(ctx, args, *id, "set_retention"));
            return args.text("strategy");
        }

        Result<std::string> set_retention_control(Context &ctx, const Args &args)
        {
            const auto named = strategy_name(ctx, args);
            UPF_TRY(named);
            const auto id = ctx.root().get_upf_retention_by_name(named->name);
            if (!id.valid())
                return fail("UPF-011", std::format("there is no retention strategy {}", named->name));
            UPF_TRY(add_retention_signals(ctx, args, id, "set_retention_control"));
            return "";
        }
    }

    void add_strategy_commands(Commands &commands)
    {
        const std::vector<Option> common{{.name = "-domain", .required = true},
                                         {"-elements", Type::list},
                                         {"-exclude_elements", Type::list},
                                         {"-instance", Type::list},
                                         {"-update", Type::flag},
                                         {.name = "-transitive", .type = Type::boolean, .unused = true}};
        const std::vector<Option> placement{{"-applies_to"},
                                            {"-source"},
                                            {"-sink"},
                                            {"-location"},
                                            {"-name_prefix"},
                                            {"-name_suffix"},
                                            {.name = "-applies_to_boundary", .unused = true},
                                            {.name = "-use_equivalence", .type = Type::boolean, .unused = true},
                                            {.name = "-use_functional_equivalence", .type = Type::boolean, .unused = true}};
        const auto options = [&](std::initializer_list<std::vector<Option>> groups)
        {
            std::vector<Option> out;
            for (const std::vector<Option> &group : groups)
                out.insert(out.end(), group.begin(), group.end());
            return out;
        };
        commands["set_isolation"] = {.spec = {.options = options({common, placement,
                                                                  {{"-no_isolation", Type::flag},
                                                                   {"-force_isolation", Type::flag},
                                                                   {"-diff_supply_only", Type::boolean},
                                                                   {"-clamp_value", Type::list},
                                                                   {"-isolation_signal", Type::list},
                                                                   {"-isolation_sense", Type::list},
                                                                   {"-isolation_supply", Type::list},
                                                                   {"-isolation_supply_set", Type::list},
                                                                   {"-isolation_power_net"},
                                                                   {"-isolation_ground_net"},
                                                                   {.name = "-applies_to_clamp", .unused = true},
                                                                   {.name = "-applies_to_sink_off_clamp", .unused = true},
                                                                   {.name = "-applies_to_source_off_clamp", .unused = true},
                                                                   {.name = "-sink_off_clamp", .type = Type::list, .unused = true},
                                                                   {.name = "-source_off_clamp", .type = Type::list, .unused = true},
                                                                   {.name = "-async_set_reset", .type = Type::list, .unused = true},
                                                                   {.name = "-async_clamp_value", .unused = true}}}),
                                              .positionals = {{"strategy"}}},
                                     .run = set_isolation,
                                     .run_raw = {}};
        commands["set_isolation_control"] = {.spec = {.options = {{.name = "-domain", .required = true},
                                                                  {.name = "-isolation_signal", .type = Type::list, .required = true},
                                                                  {"-isolation_sense", Type::list},
                                                                  {"-location"}},
                                                      .positionals = {{"strategy"}}},
                                             .run = set_isolation_control,
                                             .run_raw = {}};
        commands["set_level_shifter"] = {.spec = {.options = options({common, placement,
                                                                      {{"-no_shift", Type::flag},
                                                                       {"-force_shift", Type::flag},
                                                                       {"-rule"},
                                                                       {"-threshold"},
                                                                       {"-input_supply"},
                                                                       {"-output_supply"},
                                                                       {"-internal_supply"},
                                                                       {"-input_supply_set"},
                                                                       {"-output_supply_set"},
                                                                       {"-internal_supply_set"}}}),
                                                  .positionals = {{"strategy"}}},
                                         .run = set_level_shifter,
                                         .run_raw = {}};
        commands["set_retention"] = {.spec = {.options = options({common,
                                                                  {{"-retention_supply"},
                                                                   {"-retention_supply_set"},
                                                                   {"-retention_power_net"},
                                                                   {"-retention_ground_net"},
                                                                   {"-no_retention", Type::flag},
                                                                   {"-save_signal", Type::list},
                                                                   {"-restore_signal", Type::list},
                                                                   {"-save_condition"},
                                                                   {"-restore_condition"},
                                                                   {"-retention_condition"},
                                                                   {"-use_retention_as_primary", Type::flag},
                                                                   {.name = "-applies_to", .unused = true},
                                                                   {.name = "-parameters", .type = Type::list, .unused = true}}}),
                                              .positionals = {{"strategy"}}},
                                     .run = set_retention,
                                     .run_raw = {}};
        commands["set_retention_control"] = {.spec = {.options = {{.name = "-domain", .required = true},
                                                                  {.name = "-save_signal", .type = Type::list, .required = true},
                                                                  {.name = "-restore_signal", .type = Type::list, .required = true},
                                                                  {.name = "-assert_r_mutex", .type = Type::list, .repeatable = true, .unused = true},
                                                                  {.name = "-assert_s_mutex", .type = Type::list, .repeatable = true, .unused = true},
                                                                  {.name = "-assert_rs_mutex", .type = Type::list, .repeatable = true, .unused = true}},
                                                      .positionals = {{"strategy"}}},
                                             .run = set_retention_control,
                                             .run_raw = {}};
    }
}
