#include "fixture.hpp"

using namespace upf::test;

namespace
{
    struct Strategies : Fixture
    {
        Strategies()
        {
            ok({"create_supply_net VDD", "create_supply_net VSS", "create_supply_set SS -function {power VDD}", "create_power_domain PD -elements u_core",
                "create_power_domain TOP"});
        }

        const le::UpfIsolationData &isolation(const std::string &name) { return *root().get_upf_isolation(root().get_upf_isolation_by_name(name)); }
        const le::UpfLevelShifterData &shifter(const std::string &name) { return *root().get_upf_level_shifter(root().get_upf_level_shifter_by_name(name)); }
        const le::UpfRetentionData &retention(const std::string &name) { return *root().get_upf_retention(root().get_upf_retention_by_name(name)); }
        std::vector<le::UpfControlSignalId> controls(const std::string &name)
        {
            const auto isolation = root().get_upf_isolation_by_name(name);
            return isolation.valid() ? root().get_upf_isolation_controls(isolation) : root().get_upf_retention_controls(root().get_upf_retention_by_name(name));
        }
        static le::InstanceId isolation_cell(const le::Root &root)
        {
            return root.get_instance_by_name(root.get_design_schematic(design(root, "aon_blk")), "u_iso");
        }
        const le::UpfControlSignalData &control(le::UpfControlSignalId id) { return *root().get_upf_control_signal(id); }
    };
}

TEST(Strategies, Isolation)
{
    Strategies f;
    f.ok("set_isolation iso -domain PD -applies_to outputs -clamp_value 1 -isolation_supply_set SS -isolation_signal iso_en -isolation_sense low "
         "-source PD -sink SS -location parent -name_prefix i_ -instance {{u_aon/u_iso A}} -diff_supply_only TRUE");
    const auto &iso = f.isolation("PD.iso");
    EXPECT_TRUE(iso.whole_domain);
    EXPECT_EQ(iso.applies_to, le::UpfBoundary::OUTPUTS);
    EXPECT_EQ(iso.clamp_values, Names{"1"});
    EXPECT_EQ(iso.isolation_supplies, Names{"SS"});
    EXPECT_EQ(iso.source_supply, "PD");
    EXPECT_EQ(iso.sink_supply, "SS");
    EXPECT_EQ(iso.location, "parent");
    EXPECT_EQ(names(f.root(), iso.instances), Names{"u_aon/u_iso"});
    EXPECT_TRUE(iso.diff_supply_only);
    ASSERT_EQ(f.controls("PD.iso").size(), 1u);
    EXPECT_EQ(f.control(f.controls("PD.iso")[0]).sense, le::UpfSense::LOW);
    EXPECT_EQ(f.root().get_net(f.control(f.controls("PD.iso")[0]).net.id)->name, "iso_en");
    EXPECT_FALSE(f.isolation("PD.iso").no_isolation);
}

TEST(Strategies, ExistingCellsFollowARename)
{
    Strategies f;
    f.ok({"set_isolation iso -domain PD -instance {{{u_aon/u_iso} A}}", "set_retention ret -domain PD -instance {u_core/r1}"});
    {
        auto view = f.session.write("rename");
        ASSERT_TRUE(view.update_instance(f.isolation_cell(view.root()), {.name = "u_new"}));
    }
    EXPECT_EQ(names(f.root(), f.isolation("PD.iso").instances), Names{"u_aon/u_new"});
    EXPECT_EQ(names(f.root(), f.retention("PD.ret").instances), Names{"u_core/r1"});
    EXPECT_EQ(f.error("set_isolation x -domain PD -instance nope"), "UPF-010");
    EXPECT_EQ(f.error("set_isolation x -domain PD -instance {{u_aon/u_new A B}}"), "UPF-003");
}

TEST(Strategies, IsolationTheOldWay)
{
    Strategies f;
    f.ok({"set_isolation iso -domain PD -isolation_power_net VDD -isolation_ground_net VSS -elements {u_core/q}",
          "set_isolation_control iso -domain PD -isolation_signal iso_en -isolation_sense high -location self"});
    EXPECT_FALSE(f.isolation("PD.iso").applies_to) << "the command doesn't say";
    EXPECT_FALSE(f.isolation("PD.iso").whole_domain);
    EXPECT_EQ(f.isolation("PD.iso").pins.size(), 1u);
    EXPECT_EQ(f.isolation("PD.iso").power_net, "VDD");
    EXPECT_EQ(f.isolation("PD.iso").location, "self");
    EXPECT_EQ(f.controls("PD.iso").size(), 1u);
    EXPECT_EQ(f.error("set_isolation_control iso -domain PD -isolation_signal iso_en"), "UPF-012");
    EXPECT_EQ(f.error("set_isolation_control none -domain PD -isolation_signal iso_en"), "UPF-011");
}

TEST(Strategies, UpdateKeepsWhatItDoesntSay)
{
    Strategies f;
    f.ok({"set_isolation iso -domain PD -elements {u_core/q} -clamp_value 0 -location self", "set_isolation iso -domain PD -update -clamp_value 1 -elements {u_core/d}"});
    const auto &iso = f.isolation("PD.iso");
    EXPECT_EQ(iso.pins.size(), 2u);
    EXPECT_FALSE(iso.whole_domain);
    EXPECT_EQ(iso.clamp_values, Names{"1"});
    EXPECT_EQ(iso.location, "self");
    f.ok({"set_level_shifter ls -domain PD -applies_to inputs", "set_level_shifter ls -domain PD -update -threshold 0.1"});
    EXPECT_TRUE(f.shifter("PD.ls").whole_domain);
    EXPECT_EQ(f.shifter("PD.ls").applies_to, le::UpfBoundary::INPUTS);
    EXPECT_EQ(f.shifter("PD.ls").threshold, 0.1);
    EXPECT_EQ(f.error("set_isolation iso -domain PD"), "UPF-012");
    EXPECT_EQ(f.error("set_isolation new -domain PD -update"), "UPF-011");
}

TEST(Strategies, AnUpdateCantGiveASecondControlSignal)
{
    Strategies f;
    f.ok({"set_isolation iso -domain PD -isolation_signal iso_en", "set_retention ret -domain PD -save_signal {iso_en high}"});
    EXPECT_EQ(f.error("set_isolation iso -domain PD -update -isolation_signal clk"), "UPF-012");
    EXPECT_EQ(f.error("set_retention ret -domain PD -update -save_signal {clk high}"), "UPF-012");
    f.ok("set_retention ret -domain PD -update -restore_signal {iso_en low}");
    EXPECT_EQ(f.controls("PD.ret").size(), 2u);
}

TEST(Strategies, LevelShifter)
{
    Strategies f;
    f.ok("set_level_shifter ls -domain PD -rule low_to_high -input_supply PD.primary -output_supply_set SS -exclude_elements {u_core/clk}");
    EXPECT_EQ(f.shifter("PD.ls").rule, le::UpfShiftRule::LOW_TO_HIGH);
    EXPECT_EQ(f.shifter("PD.ls").input_supply, "PD.primary");
    EXPECT_EQ(f.shifter("PD.ls").output_supply, "SS");
    EXPECT_EQ(f.shifter("PD.ls").excluded_pins.size(), 1u);
    EXPECT_TRUE(f.shifter("PD.ls").whole_domain);
    f.ok("set_level_shifter none -domain TOP -no_shift");
    EXPECT_TRUE(f.shifter("TOP.none").no_shift);
    EXPECT_EQ(f.error("set_level_shifter x -domain PD -rule sideways"), "UPF-003");
    EXPECT_EQ(f.error("set_level_shifter x -domain PD -applies_to top"), "UPF-003");
    EXPECT_EQ(f.error("set_level_shifter x -domain PD -location roof"), "UPF-003");
    EXPECT_EQ(f.error("set_level_shifter x -domain PD -threshold big"), "UPF-003");
    EXPECT_EQ(f.error("set_level_shifter x -domain NONE"), "UPF-011");
    EXPECT_EQ(f.error("set_level_shifter x -domain PD -input_supply NONE"), "UPF-011");
}

TEST(Strategies, Retention)
{
    Strategies f;
    f.ok("set_retention ret -domain PD -elements {u_core/r1} -retention_supply SS -save_signal {iso_en posedge} -restore_signal {iso_en negedge} "
         "-retention_condition {!clk}");
    const auto &ret = f.retention("PD.ret");
    EXPECT_EQ(names(f.root(), ret.cells), Names{"u_core/r1"});
    EXPECT_EQ(ret.retention_supply, "SS");
    EXPECT_EQ(ret.retention_condition, "!clk");
    ASSERT_EQ(f.controls("PD.ret").size(), 2u);
    EXPECT_EQ(f.control(f.controls("PD.ret")[0]).role, le::UpfControlRole::SAVE);
    EXPECT_EQ(f.control(f.controls("PD.ret")[1]).sense, le::UpfSense::NEGEDGE);
    f.ok({"set_retention old -domain PD -retention_power_net VDD -retention_ground_net VSS",
          "set_retention_control old -domain PD -save_signal {iso_en high} -restore_signal {iso_en low}"});
    EXPECT_EQ(f.controls("PD.old").size(), 2u);
    EXPECT_EQ(f.error("set_retention x -domain PD -save_signal {iso_en maybe}"), "UPF-003");
    EXPECT_EQ(f.error("set_retention x -domain PD -save_signal {nope high}"), "UPF-010");
}

TEST(Strategies, CellMappings)
{
    Strategies f;
    f.ok({"set_isolation iso -domain PD", "set_level_shifter ls -domain PD", "map_isolation_cell iso -domain PD -lib_cells {ISO_X1 ISO_X2}",
          "use_interface_cell both -domain PD -strategy {iso ls} -lib_cells LSISO_X1"});
    const auto &first = *f.root().get_upf_cell_mapping(f.root().get_upf_power_intent_cell_mappings(f.id()).at(0));
    EXPECT_EQ(first.strategies, Names{"PD.iso"});
    EXPECT_EQ(first.lib_cells, (Names{"ISO_X1", "ISO_X2"}));
    EXPECT_EQ(f.root().get_upf_cell_mapping(f.root().get_upf_power_intent_cell_mappings(f.id()).at(1))->strategies, (Names{"PD.iso", "PD.ls"}));
    EXPECT_EQ(f.error("map_retention_cell iso -domain PD -lib_cells X"), "UPF-011") << "it isn't a retention strategy";
}

TEST(Strategies, Attributes)
{
    Strategies f;
    f.ok({"set_port_attributes -ports {clk u_core/q} -driver_supply SS -attribute {UPF_note a} -attribute k v",
          "set_port_attributes -elements {.} -applies_to inputs -receiver_supply_set SS", "set_design_attributes -elements {u_core} -is_macro_cell -attribute {x y}"});
    const auto &ports = *f.root().get_upf_port_attribute(f.root().get_upf_power_intent_port_attributes(f.id()).at(0));
    EXPECT_EQ(ports.ports.size(), 1u);
    EXPECT_EQ(ports.pins.size(), 1u);
    EXPECT_EQ(ports.driver_supply, "SS");
    EXPECT_EQ(ports.attribute_names, (Names{"UPF_note", "k"}));
    EXPECT_EQ(ports.attribute_values, (Names{"a", "v"}));
    const auto &all = *f.root().get_upf_port_attribute(f.root().get_upf_power_intent_port_attributes(f.id()).at(1));
    EXPECT_EQ(all.elements, Names{""});
    EXPECT_EQ(all.applies_to, le::UpfBoundary::INPUTS);
    EXPECT_TRUE(f.root().get_upf_design_attribute(f.root().get_upf_power_intent_design_attributes(f.id()).at(0))->is_macro_cell);
}
