// Power intent in the database: undo, redo, .led files (and the golden file
// of each schema version), and what deleting and editing does to it.

#include "fixture.hpp"

#include <format>
#include <unistd.h>

using namespace upf::test;

namespace
{
    // Something of every class.
    void add_everything(Fixture &f)
    {
        f.ok({"upf_version 3.1", "create_supply_port VDD", "create_supply_net VDD", "create_supply_net VSS", "create_supply_net VSW",
              "create_supply_set SS -function {power VDD} -function {ground VSS}", "create_power_domain TOP -supply {primary SS}",
              "create_power_domain PD -elements {u_core} -exclude_elements {u_core/b1}", "connect_supply_net VDD -ports {VDD u_aon/u_ls/VDDL clk}",
              "create_power_switch SW -domain PD -input_supply_port {i VDD} -output_supply_port {o VSW} -control_port {s iso_en} -on_state {on i !s} -off_state {off s}",
              "set_isolation iso -domain PD -isolation_signal iso_en -isolation_supply SS -elements {u_core/q}", "set_level_shifter ls -domain PD -threshold 0.05",
              "set_retention ret -domain PD -save_signal {iso_en high}", "add_port_state VDD -state {n 0.9} -state {off off}",
              "add_power_state SS -state {ON -supply_expr {power == {FULL_ON 0.9}}}", "add_power_state PD -state {RUN -logic_expr {SS == ON}}",
              "create_pst t -supplies VDD", "add_pst_state run -pst t -state n", "set_variation -supply VDD -range {0.9 1.1}",
              "map_isolation_cell iso -domain PD -lib_cells ISO_X1", "set_port_attributes -ports clk -driver_supply SS",
              "set_design_attributes -elements u_core -is_macro_cell", "create_logic_net en", "create_logic_port enp", "bind_checker c"});
    }

    void make_mv_current(Fixture &f)
    {
        auto view = f.session.write("current");
        ASSERT_TRUE(view.set_current_schematic(view.root().get_design_schematic(Fixture::design(view.root(), "mv"))));
    }

    // Every upf object with all its properties, as text. Objects without a
    // name have numbered tokens, which reopening a file can change.
    std::vector<std::string> described(Fixture &f)
    {
        std::vector<std::string> out;
        const le::ReadView view = f.session.read();
        const auto add = [&](const auto &ids)
        {
            EXPECT_FALSE(ids.empty()) << "add_everything makes one of every class";
            for (const auto id : ids)
            {
                std::string line = view.format_token(le::ObjectId(id));
                if (const std::size_t colon = line.rfind(':'); line.find_first_not_of("0123456789", colon + 1) == std::string::npos)
                    line.resize(colon);
                for (const le::PropertyValue &value : view.properties(le::ObjectId(id)))
                    line += " " + value.name + "=" + le::format_property_text(value);
                out.push_back(std::move(line));
            }
        };
        const le::Root &root = view.root();
        add(root.get_upf_power_intent_ids());
        add(root.get_upf_power_domain_ids());
        add(root.get_upf_isolation_ids());
        add(root.get_upf_level_shifter_ids());
        add(root.get_upf_retention_ids());
        add(root.get_upf_control_signal_ids());
        add(root.get_upf_supply_port_ids());
        add(root.get_upf_supply_net_ids());
        add(root.get_upf_supply_set_ids());
        add(root.get_upf_supply_function_ids());
        add(root.get_upf_supply_connection_ids());
        add(root.get_upf_power_switch_ids());
        add(root.get_upf_switch_state_ids());
        add(root.get_upf_supply_state_ids());
        add(root.get_upf_power_state_ids());
        add(root.get_upf_state_term_ids());
        add(root.get_upf_pst_ids());
        add(root.get_upf_pst_state_ids());
        add(root.get_upf_variation_ids());
        add(root.get_upf_cell_mapping_ids());
        add(root.get_upf_port_attribute_ids());
        add(root.get_upf_design_attribute_ids());
        add(root.get_upf_logic_net_ids());
        add(root.get_upf_logic_port_ids());
        add(root.get_upf_command_ids());
        std::ranges::sort(out);
        return out;
    }

    const std::filesystem::path golden_dir = data_dir / "led";

    // schema_ext.py's VERSION: the golden directory a new file goes in.
    constexpr const char *schema_version = "0.1.0";
}

TEST(Led, SavedAndReopenedItIsTheSame)
{
    Fixture f;
    add_everything(f);
    const auto path = std::filesystem::temp_directory_path() / std::format("upf_{}_saved.led", getpid());
    ASSERT_TRUE(f.session.write().write_db(path.string()));
    Fixture g(false);
    const auto read = g.session.write().read_db(path.string());
    std::filesystem::remove(path);
    ASSERT_TRUE(read) << read.error();
    make_mv_current(g);
    EXPECT_EQ(described(f), described(g));
    // And it goes on from there.
    const int last = g.intent().last_sequence;
    g.ok("create_supply_net MORE");
    EXPECT_EQ(g.intent().last_sequence, last + 1);
    EXPECT_EQ(g.error("create_supply_net VDD"), "UPF-012") << "names are found after reopening";
}

TEST(Led, UndoAndRedo)
{
    Fixture f;
    add_everything(f);
    const auto before = described(f);
    f.ok("set_isolation iso -domain PD -update -clamp_value 1 -elements {u_core/d}");
    f.ok("add_power_state SS -update -state {ON -logic_expr {!iso_en}}");
    const auto after = described(f);
    EXPECT_NE(before, after);
    ASSERT_TRUE(f.session.write().undo());
    ASSERT_TRUE(f.session.write().undo());
    EXPECT_EQ(described(f), before);
    ASSERT_TRUE(f.session.write().redo());
    ASSERT_TRUE(f.session.write().redo());
    EXPECT_EQ(described(f), after);
    while (upf::find_intent(f.root()))
        ASSERT_TRUE(f.session.write().undo().value_or(false));
    EXPECT_TRUE(f.root().get_upf_supply_net_ids().empty());
    f.ok("create_supply_net VDD");
}

TEST(Led, AFailedCommandLeavesNothing)
{
    Fixture f;
    add_everything(f);
    const auto before = described(f);
    EXPECT_EQ(f.error("create_power_domain NEW -elements {u_aon} -supply {primary NONE}"), "UPF-011");
    EXPECT_EQ(f.error("set_retention ret -domain PD -update -restore_condition c -restore_signal {nope high}"), "UPF-010");
    EXPECT_EQ(f.error("add_power_state SS -state {A -supply_expr {power == OFF}} -state {B -supply_expr {nope == OFF}}"), "UPF-011");
    EXPECT_EQ(described(f), before);
}

TEST(Led, DeletingTheIntentDeletesEverything)
{
    Fixture f;
    add_everything(f);
    {
        auto view = f.session.write("delete");
        ASSERT_TRUE(view.delete_upf_power_intent(*upf::find_intent(view.root())));
    }
    EXPECT_FALSE(upf::find_intent(f.root()));
    EXPECT_TRUE(f.root().get_upf_control_signal_ids().empty());
    EXPECT_TRUE(f.root().get_upf_state_term_ids().empty());
    EXPECT_TRUE(f.root().get_upf_supply_function_ids().empty());
    EXPECT_TRUE(f.root().get_upf_command_ids().empty());
    add_everything(f);
}

TEST(Led, ADeletedInstanceIsGoneUntilUndone)
{
    Fixture f;
    f.ok("create_power_domain PD -elements {r_out u_core}");
    {
        auto view = f.session.write("delete");
        const le::Root &root = view.root();
        const auto schematic = root.get_design_schematic(Fixture::design(root, "mv"));
        ASSERT_TRUE(view.delete_instance(root.get_instance_by_name(schematic, "r_out")));
    }
    const auto live = [&]
    {
        const auto cells = f.root().get_upf_power_domain(f.root().get_upf_power_domain_by_name("PD"))->cells;
        return std::ranges::count_if(cells, [&](const auto &cell) { return f.root().get_instance(cell.id) != nullptr; });
    };
    EXPECT_EQ(live(), 1);
    ASSERT_TRUE(f.session.write().undo());
    EXPECT_EQ(live(), 2);
}

TEST(Led, EverySchemaVersionsGoldenFileStillLoads)
{
    int files = 0;
    for (const auto &entry : std::filesystem::directory_iterator(golden_dir))
    {
        const auto path = entry.path() / "everything.led";
        Fixture f(false);
        const auto read = f.session.write().read_db(path.string());
        ASSERT_TRUE(read) << path << ": " << read.error();
        EXPECT_EQ(described(f).size(), 41u) << path;
        ++files;
    }
    EXPECT_GE(files, 1);
}

// Run with --gtest_also_run_disabled_tests after a schema change, and commit the file.
TEST(Led, DISABLED_WriteGoldenFileForThisSchemaVersion)
{
    Fixture f;
    add_everything(f);
    std::filesystem::create_directories(golden_dir / schema_version);
    ASSERT_TRUE(f.session.write().write_db((golden_dir / schema_version / "everything.led").string()));
}
