// The command table, and what running a command is.

#include "reader/context.hpp"

#include "upf/intent.hpp"
#include "upf/util/tcl_list.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace upf
{
    namespace
    {
        using reader::Args;
        using reader::Command;
        using reader::Commands;
        using reader::Context;
        using reader::edited;

        const Commands &commands()
        {
            static const Commands table = []
            {
                Commands out;
                reader::add_scope_commands(out);
                reader::add_domain_commands(out);
                reader::add_supply_commands(out);
                reader::add_state_commands(out);
                reader::add_strategy_commands(out);
                reader::add_other_commands(out);
                return out;
            }();
            return table;
        }

        // UPF commands that are kept as UpfCommand objects and do nothing else.
        constexpr std::array unused_commands{
            "add_parameter",
            "add_state_transition",
            "apply_power_model",
            "begin_power_model",
            "bind_checker",
            "create_abstract_power_source",
            "create_composite_domain",
            "create_hdl2upf_vct",
            "create_upf2hdl_vct",
            "create_upf_library",
            "define_always_on_cell",
            "define_diode_clamp",
            "define_isolation_cell",
            "define_level_shifter_cell",
            "define_power_model",
            "define_power_switch_cell",
            "define_retention_cell",
            "describe_state_transition",
            "end_power_model",
            "load_simstate_behavior",
            "map_repeater_cell",
            "merge_power_domains",
            "name_format",
            "query_associate_supply_set",
            "query_bind_checker",
            "query_cell_instances",
            "query_cell_mapped",
            "query_composite_domain",
            "query_design_attributes",
            "query_hdl2upf_vct",
            "query_isolation",
            "query_isolation_control",
            "query_level_shifter",
            "query_map_isolation_cell",
            "query_map_level_shifter_cell",
            "query_map_power_switch",
            "query_map_retention_cell",
            "query_name_format",
            "query_net_ports",
            "query_partial_on_translation",
            "query_pin_related_supply",
            "query_port_attributes",
            "query_port_net",
            "query_port_state",
            "query_power_domain",
            "query_power_domain_element",
            "query_power_state",
            "query_power_switch",
            "query_pst",
            "query_pst_state",
            "query_retention",
            "query_retention_control",
            "query_retention_elements",
            "query_simstate_behavior",
            "query_state_transition",
            "query_supply_net",
            "query_supply_port",
            "query_supply_set",
            "query_upf",
            "query_upf2hdl_vct",
            "query_use_interface_cell",
            "save_upf",
            "set_correlated",
            "set_equivalent",
            "set_partial_on_translation",
            "set_pin_related_supply",
            "set_power_switch",
            "set_repeater",
            "set_retention_elements",
            "set_simstate_behavior",
            "sim_assertion_control",
            "sim_corruption_control",
            "sim_replay_control",
            "upf_create_object",
            "upf_object_in_class",
            "upf_query_object_pathname",
            "upf_query_object_properties",
            "upf_query_object_type",
            "use_upf_library",
        };

        bool is_unused(std::string_view name) { return std::ranges::contains(unused_commands, name); }

        Result<void> record(Context &ctx, std::string_view name, std::span<const std::string> words, bool is_upf)
        {
            le::UpfCommandData data{};
            data.intent = ctx.intent();
            data.command = name;
            data.text = util::join_tcl_list(words);
            data.is_upf = is_upf;
            UPF_TRY(ctx.stamp(data));
            UPF_TRY(edited(ctx.view().create_upf_command(std::move(data))));
            return {};
        }

        Result<void> set_power_model(Context &ctx, std::string name)
        {
            le::UpfPowerIntentChanges changes;
            changes.power_model = std::move(name);
            UPF_TRY(edited(ctx.view().update_upf_power_intent(ctx.intent(), std::move(changes))));
            return {};
        }

        Result<std::string> not_used(Context &ctx, std::string_view name, std::span<const std::string> words)
        {
            // name_format only names cells that are still to be inserted, so it needs no warning.
            if (name != "name_format" && name != "end_power_model")
                ctx.messages().warn_once(std::string(name), "UPF-007", ctx.source(), std::format("{} is kept (UpfCommand), but has no effect", name));
            UPF_TRY(record(ctx, name, words, true));
            if (name == "begin_power_model")
                UPF_TRY(set_power_model(ctx, words.size() > 1 && !words[1].empty() ? words[1] : "model"));
            return "";
        }

        le::DesignId current_design(const le::ext::WriteView &view)
        {
            const le::Root &root = view.root();
            if (const le::LayoutData *layout = root.get_layout(view.current_layout()); layout && root.get_design_schematic(layout->design).valid())
                return layout->design;
            if (const le::SchematicData *schematic = root.get_schematic(view.current_schematic()))
                return schematic->design;
            return {};
        }
    }

    void Messages::warn(std::string_view id, std::string_view source, std::string_view text)
    {
        lines_.push_back(std::format("{}{}Warning: [{}] {}", source, source.empty() ? "" : ": ", id, text));
    }

    void Messages::warn_once(const std::string &key, std::string_view id, std::string_view source, std::string_view text)
    {
        if (seen_.insert(key).second)
            warn(id, source, text);
    }

    Result<le::UpfPowerIntentId> ensure_intent(le::ext::WriteView &view)
    {
        const le::Root &root = view.root();
        const le::DesignId design = current_design(view);
        if (!root.get_design(design))
            return fail("UPF-001", "there is no current design with a netlist: read one, link it and make its schematic current");
        if (const auto id = find_intent(root))
        {
            const le::DesignData *other = root.get_design(root.get_upf_power_intent(*id)->design);
            if (root.get_upf_power_intent(*id)->design != design)
                return fail("UPF-001", std::format("the power intent is for {}, not the current design {}: make its schematic current, or delete "
                                                   "upf_power_intent:upf first",
                                                   other ? other->name : "a design that is gone", root.get_design(design)->name));
            return *id;
        }
        le::UpfPowerIntentData data{};
        data.name = "upf";
        data.design = design;
        return edited(view.create_upf_power_intent(std::move(data)));
    }

    Result<std::string> exec(le::ext::WriteView &view, std::span<const std::string> words, const std::string &source, Messages &messages)
    {
        if (words.empty())
            return "";
        const auto intent = ensure_intent(view);
        UPF_TRY(intent);
        Context ctx(view, *intent, source, messages);
        std::string_view name = words[0];
        while (name.starts_with(':'))
            name.remove_prefix(1);

        const auto found = commands().find(name);
        if (!ctx.data().power_model.empty())
        {
            if (name == "end_power_model")
                UPF_TRY(set_power_model(ctx, ""));
            UPF_TRY(record(ctx, name, words, found != commands().end() || is_unused(name)));
            return "";
        }
        if (found == commands().end())
        {
            if (is_unused(name))
                return not_used(ctx, name, words);
            messages.warn_once(std::string(name), "UPF-006", source, std::format("{} isn't a UPF command; it is kept (UpfCommand), but has no effect", name));
            UPF_TRY(record(ctx, name, words, false));
            return "";
        }

        const Command &command = found->second;
        if (command.spec.raw)
            return command.run_raw(ctx, words);
        const auto args = reader::parse(command.spec, words);
        UPF_TRY(args);
        for (const std::string &option : args->unused())
            messages.warn_once(std::format("{} {}", name, option), "UPF-008", source, std::format("{}: {} isn't used", name, option));
        // Ports of a library model aren't in the design.
        if (name == "set_port_attributes" && args->has("-model") && args->text("-model") != ".")
            return not_used(ctx, name, words);
        return command.run(ctx, *args);
    }

    Result<std::string> exec(le::ext::WriteView &view, std::string_view line, const std::string &source, Messages &messages)
    {
        const auto words = util::split_tcl_list(line);
        UPF_TRY(words);
        return exec(view, *words, source, messages);
    }

    std::vector<std::string> command_names()
    {
        std::vector<std::string> out(unused_commands.begin(), unused_commands.end());
        for (const auto &[name, command] : commands())
            out.push_back(name);
        std::ranges::sort(out);
        return out;
    }

    Result<Scopes> scopes(le::ext::WriteView &view)
    {
        const auto intent = ensure_intent(view);
        UPF_TRY(intent);
        const le::UpfPowerIntentData &data = *view.root().get_upf_power_intent(*intent);
        return Scopes{.current = data.current_scope, .root = data.root_scope};
    }

    Result<void> set_scopes(le::ext::WriteView &view, const Scopes &scopes)
    {
        const auto intent = ensure_intent(view);
        UPF_TRY(intent);
        le::UpfPowerIntentChanges changes;
        changes.current_scope = scopes.current;
        changes.root_scope = scopes.root;
        UPF_TRY(edited(view.update_upf_power_intent(*intent, std::move(changes))));
        return {};
    }

    Result<std::string> find_scope(le::ext::WriteView &view, const std::string &name)
    {
        const auto intent = ensure_intent(view);
        UPF_TRY(intent);
        Messages none;
        Context ctx(view, *intent, "", none);
        return reader::scope_for(ctx, name);
    }

    Result<void> finish_file(le::ext::WriteView &view, const std::string &file, Messages &messages)
    {
        const auto intent = ensure_intent(view);
        UPF_TRY(intent);
        const le::UpfPowerIntentData &data = *view.root().get_upf_power_intent(*intent);
        le::UpfPowerIntentChanges changes;
        changes.files = data.files;
        changes.files->push_back(file);
        if (!data.power_model.empty())
        {
            messages.warn("UPF-019", file, std::format("power model {} has no end_power_model; it ends with the file", data.power_model));
            changes.power_model = "";
        }
        UPF_TRY(edited(view.update_upf_power_intent(*intent, std::move(changes))));
        return {};
    }
}
