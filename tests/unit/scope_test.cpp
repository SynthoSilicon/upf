// Scopes, names, find_objects, and commands that aren't modelled.

#include "fixture.hpp"

using namespace upf::test;

TEST(Source, EveryCommandThatChangesAnObjectAddsItsLine)
{
    Fixture f;
    int at = 0;
    for (const char *line : {"create_supply_net VDD", "create_supply_net VSS", "create_supply_set SS -function {power VDD}", "create_supply_set SS -update -function {ground VSS} -reference_gnd VSS",
          "create_power_domain PD -elements u_core", "create_power_domain PD -update -elements u_aon", "create_supply_net VDD -domain PD -reuse",
          "add_power_state SS -state {ON -supply_expr {power == {FULL_ON 0.9}}}", "add_power_state SS -update -state {ON -simstate NORMAL}",
          "set_isolation iso -domain PD -clamp_value 0", "set_isolation iso -domain PD -update -applies_to outputs", "set_isolation_control iso -domain PD -isolation_signal u_core/d -location parent",
          "set_retention ret -domain PD", "set_retention ret -domain PD -update -retention_supply SS",
          "set_level_shifter ls -domain PD", "set_level_shifter ls -domain PD -update -rule both",
          "create_logic_net n", "connect_logic_net n -ports u_core/d"})
    {
        const auto done = f.run(line, "t.upf:" + std::to_string(++at));
        ASSERT_TRUE(done) << line << "\n" << describe(done.error());
    }
    const le::Root &root = f.root();
    EXPECT_EQ(root.get_upf_supply_set(root.get_upf_supply_set_by_name("SS"))->source, "t.upf:3, t.upf:4");
    EXPECT_EQ(root.get_upf_supply_net(root.get_upf_supply_net_by_name("VDD"))->source, "t.upf:1, t.upf:7");
    EXPECT_EQ(root.get_upf_supply_function(root.get_upf_supply_function_by_name("SS.power"))->source, "t.upf:3") << "made and set by one command";
    EXPECT_EQ(root.get_upf_supply_function(root.get_upf_supply_function_by_name("SS.ground"))->source, "t.upf:4");
    EXPECT_EQ(root.get_upf_power_domain(root.get_upf_power_domain_by_name("PD"))->source, "t.upf:5, t.upf:6");
    EXPECT_EQ(root.get_upf_power_state(root.get_upf_power_state_by_name("SS.ON"))->source, "t.upf:8, t.upf:9");
    EXPECT_EQ(root.get_upf_isolation(root.get_upf_isolation_by_name("PD.iso"))->source, "t.upf:10, t.upf:11, t.upf:12");
    EXPECT_EQ(root.get_upf_retention(root.get_upf_retention_by_name("PD.ret"))->source, "t.upf:13, t.upf:14");
    EXPECT_EQ(root.get_upf_level_shifter(root.get_upf_level_shifter_by_name("PD.ls"))->source, "t.upf:15, t.upf:16");
    EXPECT_EQ(root.get_upf_logic_net(root.get_upf_logic_net_by_name("n"))->source, "t.upf:17, t.upf:18");
}

TEST(Scope, SetScopeReturnsThePreviousOne)
{
    Fixture f;
    EXPECT_EQ(f.ok("set_scope"), "/");
    EXPECT_EQ(f.ok("set_scope u_aon"), "/");
    EXPECT_EQ(f.ok("set_scope"), "/u_aon");
    EXPECT_EQ(f.intent().current_scope, "u_aon");
    EXPECT_EQ(f.ok("set_scope .."), "/u_aon");
    EXPECT_EQ(f.intent().current_scope, "");
    f.ok("set_scope u_core");
    f.ok("set_scope ../u_aon");
    EXPECT_EQ(f.intent().current_scope, "u_aon");
    f.ok("set_scope /");
    EXPECT_EQ(f.intent().current_scope, "");
    EXPECT_EQ(f.error("set_scope .."), "UPF-010");
    EXPECT_EQ(f.error("set_scope no_such"), "UPF-010");
}

TEST(Scope, ACellWithoutANetlistIsntAScope)
{
    Fixture f;
    {
        auto view = f.session.write("cell");
        const le::Root &root = view.root();
        const auto macro = view.create_design({.library = root.get_library_by_name("lib"), .name = "MACRO"}).value();
        ASSERT_TRUE(view.create_instance({.schematic = root.get_design_schematic(Fixture::design(root, "mv")), .name = "u_macro", .reference_design = macro}));
    }
    EXPECT_EQ(f.error("set_scope u_macro"), "UPF-010");
    EXPECT_EQ(f.error("load_upf block.upf -scope u_macro"), "UPF-010");
    f.ok("create_power_domain PD -elements u_macro");
}

TEST(Scope, NamesAreRelativeToTheScopeAndSlashIsTheTop)
{
    Fixture f;
    f.ok({"set_scope u_core", "create_supply_net VDD", "create_supply_net /VDD", "create_power_domain PD -elements {r1 /u_aon/u_ls}"});
    EXPECT_TRUE(f.root().get_upf_supply_net_by_name("u_core/VDD").valid());
    EXPECT_TRUE(f.root().get_upf_supply_net_by_name("VDD").valid());
    const auto domain = f.root().get_upf_power_domain_by_name("u_core/PD");
    ASSERT_TRUE(domain.valid());
    EXPECT_EQ(names(f.root(), f.root().get_upf_power_domain(domain)->cells), (Names{"u_core/r1", "u_aon/u_ls"}));
    EXPECT_EQ(f.root().get_upf_power_domain(domain)->scope, "u_core");
    // From the top the same objects have their full names.
    f.ok("set_scope /");
    f.ok("create_supply_set SS -function {power u_core/VDD}");
    const auto function = upf::find_supply(f.root(), "SS.power");
    ASSERT_TRUE(std::holds_alternative<le::UpfSupplyFunctionId>(function));
    EXPECT_EQ(upf::resolve_function(f.root(), std::get<le::UpfSupplyFunctionId>(function)), upf::Supply(f.root().get_upf_supply_net_by_name("u_core/VDD")));
}

TEST(Scope, ADotIsTheScopeItself)
{
    Fixture f;
    f.ok({"create_power_domain A -elements {u_core/.}", "set_scope u_core/.", "create_supply_net ./VDD", "create_power_domain B -scope /", "create_power_domain C -scope /u_aon/"});
    EXPECT_EQ(f.intent().current_scope, "u_core");
    EXPECT_TRUE(f.root().get_upf_supply_net_by_name("u_core/VDD").valid());
    EXPECT_TRUE(f.root().get_upf_power_domain_by_name("B").valid());
    EXPECT_TRUE(f.root().get_upf_power_domain_by_name("u_aon/C").valid());
}

TEST(Scope, ALoadedFilesRootIsItsScope)
{
    Fixture f;
    {
        auto view = f.session.write("scope");
        const auto scope = upf::find_scope(view, "u_core");
        ASSERT_TRUE(scope);
        EXPECT_EQ(*scope, "u_core");
        ASSERT_TRUE(upf::set_scopes(view, {.current = *scope, .root = *scope}));
    }
    EXPECT_EQ(f.ok("set_scope"), "/");
    f.ok("create_supply_net /VDD");
    EXPECT_TRUE(f.root().get_upf_supply_net_by_name("u_core/VDD").valid());
    EXPECT_EQ(f.error("set_scope .."), "UPF-010") << "above the file's top";
    EXPECT_EQ(f.ok("set_design_top core_blk"), "");
    EXPECT_EQ(f.warned("UPF-014"), 0u);
    f.ok("set_design_top mv");
    EXPECT_EQ(f.warned("UPF-014"), 1u);
}

TEST(Scope, LoadUpfNamesTheFileAndItsScopes)
{
    Fixture f;
    EXPECT_EQ(f.ok("load_upf block.upf -scope {u_core u_aon}"), "block.upf u_core u_aon");
    EXPECT_EQ(f.ok("load_upf block.upf"), "block.upf");
}

TEST(Scope, FindObjects)
{
    Fixture f;
    EXPECT_EQ(f.ok("find_objects . -pattern u_*"), "u_core u_aon");
    EXPECT_EQ(f.ok("find_objects . -pattern u_* -object_type inst -transitive"), "u_core u_aon u_aon/u_ls u_aon/u_iso u_aon/u_aob");
    EXPECT_EQ(f.ok("find_objects . -pattern *1 -object_type inst -transitive TRUE -leaf_only"), "u_core/r1 u_core/b1");
    EXPECT_EQ(f.ok("find_objects . -pattern * -object_type inst -non_leaf"), "u_core u_aon");
    EXPECT_EQ(f.ok("find_objects u_core -pattern * -object_type port -direction in"), "u_core/clk u_core/d");
    EXPECT_EQ(f.ok("find_objects . -pattern {^r_.*} -regexp -object_type inst"), "r_out");
    EXPECT_EQ(f.ok("find_objects . -pattern u_* -exact -object_type inst"), "");
    f.ok({"create_supply_net VDD", "create_supply_net VSS", "create_power_domain PD"});
    EXPECT_EQ(f.ok("find_objects . -pattern V* -object_type supply_net"), "VDD VSS");
    EXPECT_EQ(f.ok("find_objects . -pattern * -object_type power_domain"), "PD");
    f.ok("set_scope u_aon");
    EXPECT_EQ(f.ok("find_objects . -pattern u_i* -object_type inst"), "u_iso") << "from the scope, so other commands can use it";
    EXPECT_EQ(f.error("find_objects . -pattern * -object_type wire"), "UPF-003");
}

TEST(Commands, UnusedOnesAreKeptWithOneWarning)
{
    Fixture f;
    f.ok({"bind_checker chk -module {m n}", "bind_checker chk2", "name_format -isolation_prefix i_"});
    const auto &commands = f.root().get_upf_power_intent_commands(f.id());
    ASSERT_EQ(commands.size(), 3u);
    const le::UpfCommandData &first = *f.root().get_upf_command(commands[0]);
    EXPECT_EQ(first.command, "bind_checker");
    EXPECT_EQ(first.text, "bind_checker chk -module {m n}");
    EXPECT_EQ(first.source, "t.upf:1");
    EXPECT_EQ(f.warned("UPF-007"), 1u);
    f.messages = {};
    f.ok("bind_checker chk3");
    EXPECT_EQ(f.warned("UPF-007"), 1u) << "again in the next read";
}

TEST(Commands, UnusedOnesOfEveryVersionAreKnown)
{
    // One from the standard's first version, its middle ones and its last.
    for (const char *line : {"merge_power_domains PD -power_domains {A B}", "create_power_state_group g", "apply_power_model m -elements u", "create_vcm v", "load_upf_library l"})
    {
        Fixture f;
        f.ok(line);
        EXPECT_EQ(f.warned("UPF-007"), 1u) << line;
    }
}

TEST(Commands, UnknownOnesAreErrors)
{
    Fixture f;
    EXPECT_EQ(f.error("create_power_domian PD"), "UPF-006");
    f.ok("begin_power_model RAM");
    EXPECT_EQ(f.error("create_power_domian PD"), "UPF-006") << "in a power model too";
    EXPECT_EQ(f.root().get_upf_power_intent_commands(f.id()).size(), 1u);
}

TEST(Commands, APowerModelsCommandsAreOnlyKept)
{
    Fixture f;
    f.ok({"begin_power_model RAM", "create_power_domain PD_RAM -elements {no_such}", "end_power_model", "create_power_domain PD"});
    EXPECT_EQ(f.root().get_upf_power_intent_domains(f.id()).size(), 1u);
    EXPECT_EQ(f.root().get_upf_power_intent_commands(f.id()).size(), 3u);
    f.ok("begin_power_model RAM2");
    {
        auto view = f.session.write("finish");
        ASSERT_TRUE(upf::finish_file(view, "/x/t.upf", f.messages));
    }
    EXPECT_EQ(f.warned("UPF-019"), 1u);
    EXPECT_EQ(f.intent().power_model, "");
    EXPECT_EQ(f.intent().files, Names{"/x/t.upf"});
}

TEST(Commands, ModelPortAttributesAreOnlyKept)
{
    Fixture f;
    f.ok("set_port_attributes -model RAM -ports {A[0]} -driver_supply SS");
    EXPECT_TRUE(f.root().get_upf_power_intent_port_attributes(f.id()).empty());
    EXPECT_EQ(f.root().get_upf_power_intent_commands(f.id()).size(), 1u);
}

TEST(Commands, OrderAndVersion)
{
    Fixture f;
    f.ok({"upf_version 3.1", "create_supply_net A", "create_supply_net B"});
    EXPECT_EQ(f.ok("upf_version"), "3.1");
    const auto &nets = f.root().get_upf_power_intent_supply_nets(f.id());
    EXPECT_LT(f.root().get_upf_supply_net(nets[0])->sequence, f.root().get_upf_supply_net(nets[1])->sequence);
    f.ok("upf_version 9");
    EXPECT_EQ(f.warned("UPF-009"), 1u);
}

TEST(Commands, NeedACurrentDesign)
{
    Fixture f(false);
    EXPECT_EQ(f.error("create_supply_net A"), "UPF-001");
}

TEST(Commands, AnIntentIsForOneDesign)
{
    Fixture f;
    f.ok("create_supply_net A");
    {
        auto view = f.session.write("current");
        const le::Root &root = view.root();
        ASSERT_TRUE(view.set_current_schematic(root.get_design_schematic(Fixture::design(root, "core_blk"))));
    }
    EXPECT_EQ(f.error("create_supply_net B"), "UPF-001");
}

TEST(Commands, EveryNameRunsOrIsKept)
{
    const auto all = upf::command_names();
    EXPECT_TRUE(std::ranges::is_sorted(all));
    EXPECT_EQ(std::ranges::adjacent_find(all), all.end()) << "a command that is modelled isn't also in the list of unused ones";
}
