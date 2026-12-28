// The states of supplies, supply sets and domains, and power state tables.

#include "reader/context.hpp"
#include "reader/expression.hpp"

#include "upf/util/tcl_list.hpp"

#include <algorithm>
#include <format>

namespace upf::reader
{
    namespace
    {
        // Sets the voltages `values` give: nominal, or lowest and highest with
        // the nominal between them. False if they aren't one to three rising numbers.
        template <class Data>
        bool set_volts(Data &data, std::span<const std::string> values)
        {
            std::vector<double> volts;
            for (const std::string &value : values)
            {
                const auto number = to_number(value);
                if (!number)
                    return false;
                volts.push_back(*number);
            }
            if (volts.empty() || volts.size() > 3 || !std::ranges::is_sorted(volts))
                return false;
            if (volts.size() > 1)
            {
                data.voltage_min = volts.front();
                data.voltage_max = volts.back();
            }
            if (volts.size() != 2)
                data.voltage = volts[volts.size() / 2];
            return true;
        }

        Result<std::string> add_supply_states(Context &ctx, const Args &args, std::string_view command, bool port_first)
        {
            const auto supply = ctx.supply(args.text("supply"), port_first);
            UPF_TRY(supply);
            const le::Root &root = ctx.root();
            for (const std::vector<std::string> &state : args.lists("-state"))
            {
                le::UpfSupplyStateData data{};
                data.is_off = state.size() == 2 && lower(state[1]) == "off";
                if (state.size() < 2 || (!data.is_off && !set_volts(data, std::span(state).subspan(1))))
                    return fail("UPF-003", std::format("{} -state: expected a name and off, or one to three voltages, lowest first", command));
                for (const le::UpfSupplyStateId id : root.get_upf_power_intent_supply_states(ctx.intent()))
                    if (const le::UpfSupplyStateData &other = *root.get_upf_supply_state(id);
                        other.state == state[0] && other.supply == supply->name && other.port == supply->port && other.net == supply->net)
                        return exists(std::format("state of {} called", supply->name), state[0]);
                data.intent = ctx.intent();
                data.state = state[0];
                data.supply = supply->name;
                data.net = supply->net;
                data.function = supply->function;
                data.port = supply->port;
                UPF_TRY(ctx.stamp(data));
                UPF_TRY(edited(ctx.view().create_upf_supply_state(std::move(data))));
            }
            return "";
        }

        Result<std::string> create_pst(Context &ctx, const Args &args)
        {
            auto name = ctx.new_name(args.text("name"));
            UPF_TRY(name);
            if (ctx.root().get_upf_pst_by_name(*name).valid())
                return exists("power state table", *name);
            le::UpfPstData data{};
            for (const std::string &supply : args.list("-supplies"))
            {
                auto found = ctx.supply(supply, true);
                UPF_TRY(found);
                data.supplies.push_back(std::move(found->name));
            }
            data.intent = ctx.intent();
            data.name = *std::move(name);
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_pst(std::move(data))));
            return args.text("name");
        }

        Result<std::string> add_pst_state(Context &ctx, const Args &args)
        {
            const std::string table = ctx.full(args.text("-pst"));
            const auto pst = ctx.root().get_upf_pst_by_name(table);
            if (!pst.valid())
                return fail("UPF-011", std::format("there is no power state table {}", table));
            le::UpfPstStateData data{};
            data.pst = pst;
            data.state = args.text("state");
            data.name = std::format("{}.{}", table, data.state);
            data.supply_states = args.list("-state");
            if (ctx.root().get_upf_pst_state_by_name(data.name).valid())
                return exists("power state", data.name);
            const std::size_t columns = ctx.root().get_upf_pst(pst)->supplies.size();
            if (data.supply_states.size() != columns)
                return fail("UPF-003", std::format("add_pst_state {}: {} has {} supplies, not {}", data.state, table, columns, data.supply_states.size()));
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_pst_state(std::move(data))));
            return args.text("state");
        }

        // One state as add_power_state gives it.
        struct StateWords
        {
            std::string name;
            std::string supply, logic, simstate;
            std::optional<bool> illegal;
            bool update = false;
        };

        // Reads options of a state from `words`; false at one that isn't.
        Result<bool> state_option(std::span<const std::string> words, std::size_t &i, StateWords &state, Context &ctx)
        {
            const std::string &word = words[i];
            if (word == "-legal" || word == "-illegal")
                state.illegal = word == "-illegal";
            else if (word == "-update")
                state.update = true;
            else if (word == "-supply_expr" || word == "-logic_expr" || word == "-simstate" || word == "-power_expr")
            {
                if (i + 1 >= words.size())
                    return fail("UPF-004", std::format("add_power_state -state {}: {} needs a value", state.name, word));
                const std::string &value = words[++i];
                if (word == "-supply_expr")
                    state.supply = both(state.supply, value);
                else if (word == "-logic_expr")
                    state.logic = both(state.logic, value);
                else if (word == "-simstate")
                    state.simstate = value;
                else
                    ctx.messages().warn_once("add_power_state -power_expr", "UPF-008", ctx.source(), "add_power_state: -power_expr isn't used");
            }
            else
                return false;
            return true;
        }

        struct Object
        {
            std::string name;
            le::UpfSupplySetId set;
            le::UpfPowerDomainId domain;
        };

        // The supply `name` is in a state of `object`: a function of a supply
        // set or of a domain's own ones, else any supply in scope.
        std::optional<SupplyRef> state_supply(Context &ctx, const Object &object, const std::string &name)
        {
            if (object.set.valid() || object.domain.valid())
                if (auto own = ctx.supply_at(object.name + "." + name))
                    return own;
            return ctx.supply_at(ctx.full(name));
        }

        // The other object `name` is, whose state a logic expression can name.
        std::optional<Object> state_object(Context &ctx, const Object &object, const std::string &name)
        {
            for (const std::string &full : {object.name + "." + name, ctx.full(name)})
            {
                if (const auto domain = ctx.root().get_upf_power_domain_by_name(full); domain.valid())
                    return Object{.name = full, .set = {}, .domain = domain};
                if (const auto set = ctx.supply_set_at(full))
                    return Object{.name = full, .set = *set, .domain = {}};
            }
            // Something else that add_power_state gave states.
            const std::string full = ctx.full(name);
            for (const le::UpfPowerStateId id : ctx.root().get_upf_power_intent_power_states(ctx.intent()))
                if (ctx.root().get_upf_power_state(id)->object_name == full)
                    return Object{.name = full, .set = {}, .domain = {}};
            return std::nullopt;
        }

        // What the state's expressions say of supplies and of other objects.
        Result<void> add_terms(Context &ctx, le::UpfPowerStateId id, const Object &object)
        {
            const le::UpfPowerStateData &state = *ctx.root().get_upf_power_state(id);
            const std::string name = state.name, supply_text = state.supply_expression, logic_text = state.logic_expression;
            std::vector<le::UpfStateTermData> terms;
            const auto not_understood = [&](std::string_view what)
            {
                ctx.warn("UPF-015", std::format("power state {}: {} in its supply expression isn't understood, so what it says of supplies is only kept as text",
                                                name, what));
                terms.clear();
            };

            const auto supplies = parse_conjunction(supply_text);
            if (!supplies || supplies->others > 0)
                not_understood("something other than comparisons joined by &&");
            else
                for (const Comparison &comparison : supplies->comparisons)
                {
                    auto supply = state_supply(ctx, object, comparison.name);
                    if (!supply)
                        return fail("UPF-011", std::format("power state {}: there is no supply {}", name, comparison.name));
                    le::UpfStateTermData term{};
                    term.is_supply = true;
                    term.negated = comparison.negated;
                    const std::string status = comparison.value[0];
                    const auto known = le::upf_supply_status_from_string(status);
                    // Anything else is the name of one of the supply's own states.
                    if (known)
                        term.status = *known;
                    else
                        term.state = status;
                    const auto volts = std::span(comparison.value).subspan(1);
                    if (!volts.empty() && (!known || !set_volts(term, volts)))
                    {
                        not_understood(comparison.name);
                        break;
                    }
                    term.object_name = std::move(supply->name);
                    term.net = supply->net;
                    term.function = supply->function;
                    term.port = supply->port;
                    terms.push_back(std::move(term));
                }

            // Signals stay in the logic expression: only other objects' states are terms.
            if (const auto logic = parse_conjunction(logic_text))
                for (const Comparison &comparison : logic->comparisons)
                {
                    if (comparison.value.size() != 1)
                        continue;
                    const auto other = state_object(ctx, object, comparison.name);
                    if (!other)
                        continue;
                    le::UpfStateTermData term{};
                    term.negated = comparison.negated;
                    term.state = comparison.value[0];
                    term.object_name = other->name;
                    term.supply_set = other->set;
                    term.domain = other->domain;
                    terms.push_back(std::move(term));
                }
            for (le::UpfStateTermData &term : terms)
            {
                term.power_state = id;
                UPF_TRY(ctx.stamp(term));
                UPF_TRY(edited(ctx.view().create_upf_state_term(std::move(term))));
            }
            return {};
        }

        Result<std::string> add_power_state(Context &ctx, std::span<const std::string> words)
        {
            std::string kind;
            std::optional<std::string> given;
            bool update = false, complete = false;
            std::vector<StateWords> states;
            for (std::size_t i = 1; i < words.size(); ++i)
            {
                const std::string &word = words[i];
                if (word == "-supply" || word == "-domain" || word == "-group" || word == "-model" || word == "-instance")
                {
                    if (!kind.empty())
                        return fail("UPF-005", std::format("add_power_state: {} and {} can't be used together", kind, word));
                    kind = word;
                }
                else if (word == "-complete")
                {
                    complete = true;
                    ctx.messages().warn_once("add_power_state -complete", "UPF-008", ctx.source(), "add_power_state: -complete isn't used");
                }
                else if (word == "-state")
                {
                    if (i + 1 >= words.size())
                        return fail("UPF-004", "add_power_state: -state needs a value");
                    // {NAME options}, or NAME {options} as UPF 2.0 has it.
                    auto state = util::split_tcl_list(words[++i]);
                    UPF_TRY(state);
                    if (state->empty())
                        return fail("UPF-004", "add_power_state: -state needs a name");
                    if (state->size() == 1 && i + 1 < words.size())
                        if (auto more = util::split_tcl_list(words[i + 1]); more && (more->empty() || (more->size() > 1 && more->front().starts_with('-'))))
                        {
                            state->insert(state->end(), more->begin(), more->end());
                            ++i;
                        }
                    StateWords one{.name = state->front(), .supply = {}, .logic = {}, .simstate = {}, .illegal = {}};
                    for (std::size_t j = 1; j < state->size(); ++j)
                    {
                        const auto taken = state_option(*state, j, one, ctx);
                        UPF_TRY(taken);
                        if (!*taken)
                            return fail("UPF-002", std::format("add_power_state -state {}: unknown option {}", one.name, (*state)[j]));
                    }
                    states.push_back(std::move(one));
                }
                else if (word == "-update" && states.empty())
                    update = true;
                else if (word.starts_with('-'))
                {
                    const auto taken = states.empty() ? Result<bool>(false) : state_option(words, i, states.back(), ctx);
                    UPF_TRY(taken);
                    if (!*taken)
                        return fail("UPF-002", std::format("add_power_state: unknown option {}", word));
                }
                else if (!given)
                    given = word;
                else
                    return fail("UPF-005", std::format("add_power_state: unexpected argument '{}'", word));
            }
            if (!given)
                return fail("UPF-004", "add_power_state: missing argument object");
            if (states.empty() && !complete)
                return fail("UPF-004", "add_power_state: -state is required");

            Object object{.name = ctx.full(*given), .set = {}, .domain = {}};
            if (kind.empty() || kind == "-domain")
                object.domain = ctx.root().get_upf_power_domain_by_name(object.name);
            if (kind == "-domain" && !object.domain.valid())
                return fail("UPF-011", std::format("there is no power domain {}", object.name));
            if (!object.domain.valid() && (kind.empty() || kind == "-supply"))
            {
                const auto set = ctx.supply_set_at(object.name);
                UPF_TRY(set);
                object.set = *set;
            }
            for (StateWords &state : states)
            {
                const std::string name = std::format("{}.{}", object.name, state.name);
                le::UpfPowerStateId id = ctx.root().get_upf_power_state_by_name(name);
                if (id.valid() && !update && !state.update)
                    return exists("power state", name);
                if (id.valid())
                {
                    const le::UpfPowerStateData &old = *ctx.root().get_upf_power_state(id);
                    le::UpfPowerStateChanges changes;
                    changes.supply_expression = both(old.supply_expression, state.supply);
                    changes.logic_expression = both(old.logic_expression, state.logic);
                    if (!state.simstate.empty())
                        changes.simstate = state.simstate;
                    changes.illegal = state.illegal.value_or(old.illegal);
                    changes.source = ctx.changed_at(old.source);
                    UPF_TRY(edited(ctx.view().update_upf_power_state(id, std::move(changes))));
                    const std::vector<le::UpfStateTermId> terms = ctx.root().get_upf_power_state_terms(id);
                    UPF_TRY(edited(ctx.view().delete_upf_state_term_batch(terms)));
                }
                else
                {
                    le::UpfPowerStateData data{};
                    data.intent = ctx.intent();
                    data.name = name;
                    data.state = state.name;
                    data.object_name = object.name;
                    data.supply_set = object.set;
                    data.domain = object.domain;
                    data.supply_expression = std::move(state.supply);
                    data.logic_expression = std::move(state.logic);
                    data.simstate = std::move(state.simstate);
                    data.illegal = state.illegal.value_or(false);
                    UPF_TRY(ctx.stamp(data));
                    const auto made = edited(ctx.view().create_upf_power_state(std::move(data)));
                    UPF_TRY(made);
                    id = *made;
                }
                UPF_TRY(add_terms(ctx, id, object));
            }
            return "";
        }

        Result<std::string> set_variation(Context &ctx, const Args &args)
        {
            le::UpfVariationData data{};
            for (const std::string &name : args.list("-supply"))
            {
                auto supply = ctx.supply(name);
                // A whole supply set can vary too.
                if (!supply)
                {
                    auto set = ctx.supply_of(name);
                    if (!set)
                        return std::unexpected(supply.error());
                    data.supplies.push_back(*std::move(set));
                    continue;
                }
                data.supplies.push_back(std::move(supply->name));
            }
            for (const std::string &value : args.list("-range"))
            {
                const auto number = to_number(value);
                if (!number)
                    return fail("UPF-003", std::format("set_variation -range: '{}' isn't a number", value));
                data.range.push_back(*number);
            }
            std::ranges::sort(data.range);
            data.intent = ctx.intent();
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_variation(std::move(data))));
            return "";
        }
    }

    void add_state_commands(Commands &commands)
    {
        const Spec states{.options = {{.name = "-state", .type = Type::list, .repeatable = true, .required = true}}, .positionals = {{"supply"}}};
        commands["add_port_state"] = {
            .spec = states, .run = [](Context &ctx, const Args &args) { return add_supply_states(ctx, args, "add_port_state", true); }, .run_raw = {}};
        commands["add_supply_state"] = {
            .spec = states, .run = [](Context &ctx, const Args &args) { return add_supply_states(ctx, args, "add_supply_state", false); }, .run_raw = {}};
        commands["create_pst"] = {
            .spec = {.options = {{.name = "-supplies", .type = Type::list, .required = true}}, .positionals = {{"name"}}}, .run = create_pst, .run_raw = {}};
        commands["add_pst_state"] = {
            .spec = {.options = {{.name = "-pst", .required = true}, {.name = "-state", .type = Type::list, .required = true}}, .positionals = {{"state"}}},
            .run = add_pst_state,
            .run_raw = {}};
        commands["add_power_state"] = {.spec = {.options = {}, .positionals = {}, .raw = true}, .run = {}, .run_raw = add_power_state};
        commands["set_variation"] = {.spec = {.options = {{.name = "-supply", .type = Type::list, .required = true},
                                                          {.name = "-range", .type = Type::list, .required = true}},
                                              .positionals = {}},
                                     .run = set_variation,
                                     .run_raw = {}};
    }
}
