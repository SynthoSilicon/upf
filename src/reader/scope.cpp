// The commands about where commands run: versions, scopes, loading files, and
// looking for design objects.

#include "reader/context.hpp"

#include "upf/util/match.hpp"
#include "upf/util/tcl_list.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace upf::reader
{
    namespace
    {
        constexpr std::array known_versions{"1.0", "2.0", "2.1", "3.0", "3.1", "4.0"};

        Result<std::string> upf_version(Context &ctx, const Args &args)
        {
            if (!args.has("version"))
                return ctx.data().version;
            const std::string version = args.text("version");
            if (!std::ranges::contains(known_versions, version))
                ctx.warn("UPF-009", std::format("UPF version {} isn't one this reader knows (1.0 to 4.0); reading it anyway", version));
            le::UpfPowerIntentChanges changes;
            changes.version = version;
            UPF_TRY(edited(ctx.view().update_upf_power_intent(ctx.intent(), std::move(changes))));
            return version;
        }

        Result<std::string> scope_named(Context &ctx, const std::string &name)
        {
            std::string scope;
            const std::string &root = ctx.data().root_scope;
            if (name == ".." || name.starts_with("../"))
            {
                scope = ctx.data().current_scope;
                std::string_view rest = name;
                while (rest == ".." || rest.starts_with("../"))
                {
                    if (scope == root)
                        return fail("UPF-010", std::format("set_scope: {} is above the top", name));
                    // One instance up, whose own name may hold a /.
                    do
                        scope.resize(scope.rfind('/') == std::string::npos ? 0 : scope.rfind('/'));
                    while (scope != root && !ctx.level(scope));
                    rest.remove_prefix(std::min<std::size_t>(rest.size(), 3));
                }
                if (!rest.empty())
                    scope += (scope.empty() ? "" : "/") + std::string(rest);
            }
            else
                scope = ctx.full(name);
            const auto level = ctx.level(scope);
            if (!level)
                return fail("UPF-010", std::format("there is no instance {}", scope));
            if (!level->schematic.valid())
                return fail("UPF-010", std::format("{} has no netlist, so it can't be a scope", scope));
            return scope;
        }

        // A scope as commands name it: / is the root scope.
        std::string rooted(const Context &ctx, const std::string &scope)
        {
            const std::string &root = ctx.data().root_scope;
            if (scope == root)
                return "/";
            return "/" + (root.empty() || !scope.starts_with(root + "/") ? scope : scope.substr(root.size() + 1));
        }

        Result<std::string> set_scope(Context &ctx, const Args &args)
        {
            const std::string before = rooted(ctx, ctx.data().current_scope);
            if (!args.has("instance"))
                return before;
            auto scope = scope_named(ctx, args.text("instance"));
            UPF_TRY(scope);
            le::UpfPowerIntentChanges changes;
            changes.current_scope = std::move(*scope);
            UPF_TRY(edited(ctx.view().update_upf_power_intent(ctx.intent(), std::move(changes))));
            return before;
        }

        Result<std::string> set_design_top(Context &ctx, const Args &args)
        {
            const auto level = ctx.level(ctx.data().root_scope);
            const le::DesignId design = level && level->instance.valid() ? ctx.root().get_instance(level->instance)->reference_design : ctx.data().design;
            const std::string &name = ctx.root().get_design(design)->name;
            if (args.text("root") != name)
                ctx.warn("UPF-014", std::format("set_design_top: the file is for {}, and is read for {}", args.text("root"), name));
            return "";
        }

        // The file, and the scopes to run it in: the Tcl layer runs it.
        Result<std::string> load_upf(Context &ctx, const Args &args)
        {
            std::vector<std::string> out{args.text("file")};
            for (const std::string &name : args.list("-scope"))
            {
                auto scope = scope_named(ctx, name);
                UPF_TRY(scope);
                out.push_back(std::move(*scope));
            }
            return util::join_tcl_list(out);
        }

        // An object find_objects can return: its full name, and what it's filtered by.
        struct Finder
        {
            Context &ctx;
            std::string type;
            std::string base; // the searched scope's full name
            util::Pattern pattern;
            bool whole_path = false;
            bool transitive = false;
            std::optional<bool> leaf;
            std::optional<le::SignalDirection> direction;
            std::optional<le::UpfDirection> supply_direction;
            std::vector<std::string> found;

            void add(const std::string &full)
            {
                std::string_view name = full;
                if (!base.empty())
                    name.remove_prefix(base.size() + 1);
                if (!whole_path)
                    name.remove_prefix(name.rfind('/') + 1);
                if (pattern.matches(name))
                    found.push_back(ctx.relative(full));
            }

            void design(le::SchematicId schematic, const std::string &path)
            {
                const le::Root &root = ctx.root();
                const auto name = [&](const std::string &object) { return path.empty() ? object : path + "/" + object; };
                if (type.empty() || type == "port")
                    for (const le::PortId id : root.get_schematic_ports(schematic))
                        if (const le::PortData &port = *root.get_port(id); !direction || port.direction == *direction)
                            add(name(port.name));
                if (type.empty() || type == "net")
                    for (const le::NetId id : root.get_schematic_nets(schematic))
                    {
                        const std::string &net = root.get_net(id)->name;
                        // Without a type, a port and its net are one name.
                        if (!type.empty() || !root.get_port_by_name(schematic, net).valid())
                            add(name(net));
                    }
                for (const le::InstanceId id : root.get_schematic_instances(schematic))
                {
                    const le::InstanceData &instance = *root.get_instance(id);
                    const le::SchematicId below = root.get_design_schematic(instance.reference_design);
                    const bool is_leaf = !below.valid() || root.get_schematic_instances(below).empty();
                    if ((type.empty() || type == "inst") && (!leaf || *leaf == is_leaf))
                        add(name(instance.name));
                    if (transitive && !is_leaf)
                        design(below, name(instance.name));
                }
            }

            template <class Id, class Get>
            void intent(const std::vector<Id> &ids, const Get &get)
            {
                for (const Id id : ids)
                {
                    const std::string &full = get(id);
                    if (full.empty() || (!base.empty() && !full.starts_with(base + "/")))
                        continue;
                    if (transitive || full.find('/', base.empty() ? 0 : base.size() + 1) == std::string::npos)
                        add(full);
                }
            }
        };

        Result<std::string> find_objects(Context &ctx, const Args &args)
        {
            auto base = scope_named(ctx, args.text("scope"));
            UPF_TRY(base);
            if (args.flag("-exact") && args.flag("-regexp"))
                return fail("UPF-005", "find_objects: -exact and -regexp can't be used together");
            std::string text = args.text("-pattern");
            if (args.flag("-exact"))
            {
                std::string escaped;
                for (const char c : text)
                    escaped += std::string_view("*?[]\\").contains(c) ? std::string{'\\', c} : std::string{c};
                text = std::move(escaped);
            }
            auto pattern = util::Pattern::make(text, args.flag("-regexp"), args.flag("-ignore_case"));
            UPF_TRY(pattern);
            Finder finder{.ctx = ctx,
                          .type = lower(args.text("-object_type")),
                          .base = *base,
                          .pattern = *std::move(pattern),
                          .whole_path = text.contains('/'),
                          .transitive = args.flag("-transitive"),
                          .leaf = {},
                          .direction = {},
                          .supply_direction = {},
                          .found = {}};
            if (args.flag("-leaf_only") || args.flag("-non_leaf"))
                finder.leaf = args.flag("-leaf_only");
            if (args.has("-direction"))
            {
                const std::string direction = lower(args.text("-direction"));
                if (direction != "in" && direction != "out" && direction != "inout")
                    return fail("UPF-003", std::format("find_objects -direction: '{}' isn't in, out or inout", args.text("-direction")));
                finder.direction = direction == "in" ? le::SignalDirection::INPUT : direction == "out" ? le::SignalDirection::OUTPUT : le::SignalDirection::INOUT;
                finder.supply_direction = direction == "in" ? le::UpfDirection::IN : direction == "out" ? le::UpfDirection::OUT : le::UpfDirection::INOUT;
            }
            const le::Root &root = ctx.root();
            const le::UpfPowerIntentId intent = ctx.intent();
            if (finder.type.empty() || finder.type == "inst" || finder.type == "port" || finder.type == "net")
                finder.design(ctx.level(*base)->schematic, *base);
            else if (finder.type == "supply_port")
                finder.intent(root.get_upf_power_intent_supply_ports(intent),
                              [&](le::UpfSupplyPortId id)
                              {
                                  const le::UpfSupplyPortData &port = *root.get_upf_supply_port(id);
                                  return !finder.supply_direction || port.direction == *finder.supply_direction ? port.name : std::string();
                              });
            else if (finder.type == "supply_net")
                finder.intent(root.get_upf_power_intent_supply_nets(intent), [&](le::UpfSupplyNetId id) { return root.get_upf_supply_net(id)->name; });
            else if (finder.type == "supply_set")
                finder.intent(root.get_upf_power_intent_supply_sets(intent), [&](le::UpfSupplySetId id) { return root.get_upf_supply_set(id)->name; });
            else if (finder.type == "power_domain")
                finder.intent(root.get_upf_power_intent_domains(intent), [&](le::UpfPowerDomainId id) { return root.get_upf_power_domain(id)->name; });
            else
                return fail("UPF-003", std::format("find_objects -object_type: '{}' isn't inst, port, net, supply_port, supply_net, supply_set or power_domain",
                                                   args.text("-object_type")));
            return util::join_tcl_list(finder.found);
        }
    }

    Result<std::string> scope_for(Context &ctx, const std::string &name) { return scope_named(ctx, name); }

    void add_scope_commands(Commands &commands)
    {
        commands["upf_version"] = {.spec = {.options = {}, .positionals = {{"version", false}}}, .run = upf_version, .run_raw = {}};
        commands["set_scope"] = {.spec = {.options = {}, .positionals = {{"instance", false}}}, .run = set_scope, .run_raw = {}};
        commands["set_design_top"] = {.spec = {.options = {}, .positionals = {{"root"}}}, .run = set_design_top, .run_raw = {}};
        const Spec load{.options = {{"-scope", Type::list},
                                    {.name = "-version", .unused = true},
                                    {.name = "-hide_globals", .type = Type::flag, .unused = true},
                                    {.name = "-params", .type = Type::list, .unused = true}},
                        .positionals = {{"file"}}};
        commands["load_upf"] = {.spec = load, .run = load_upf, .run_raw = {}};
        commands["load_upf_protected"] = {.spec = load, .run = load_upf, .run_raw = {}};
        commands["find_objects"] = {.spec = {.options = {{.name = "-pattern", .required = true},
                                                         {"-object_type"},
                                                         {"-direction"},
                                                         {"-transitive", Type::boolean},
                                                         {"-regexp", Type::flag},
                                                         {"-exact", Type::flag},
                                                         {"-ignore_case", Type::flag},
                                                         {"-non_leaf", Type::flag},
                                                         {"-leaf_only", Type::flag},
                                                         {.name = "-traverse_macros", .type = Type::boolean, .unused = true}},
                                             .positionals = {{"scope"}}},
                                    .run = find_objects,
                                    .run_raw = {}};
    }
}
