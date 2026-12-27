#include "fixture.hpp"

using namespace upf::test;

namespace
{
    struct States : Fixture
    {
        States()
        {
            ok({"create_supply_port VDD", "create_supply_net VDD", "create_supply_net VSS", "create_supply_set SS -function {power VDD} -function {ground VSS}",
                "create_power_domain PD", "associate_supply_set SS -handle PD.primary"});
        }

        const le::UpfPowerStateData &state(const std::string &name) { return *root().get_upf_power_state(root().get_upf_power_state_by_name(name)); }
        std::vector<le::UpfStateTermId> terms(const std::string &name) { return root().get_upf_power_state_terms(root().get_upf_power_state_by_name(name)); }
        const le::UpfStateTermData &term(const std::string &name, std::size_t i) { return *root().get_upf_state_term(terms(name).at(i)); }
    };
}

TEST(States, PortStates)
{
    States f;
    f.ok("add_port_state VDD -state {low 0.8} -state {range 0.7 0.9} -state {all 0.7 0.8 0.9} -state {gone off}");
    const auto at = [&](std::size_t i) -> const le::UpfSupplyStateData & { return *f.root().get_upf_supply_state(f.root().get_upf_power_intent_supply_states(f.id()).at(i)); };
    EXPECT_TRUE(at(0).port.valid());
    EXPECT_FALSE(at(0).net.valid());
    EXPECT_EQ(at(0).voltage, 0.8);
    EXPECT_FALSE(at(0).voltage_min);
    EXPECT_FALSE(at(1).voltage);
    EXPECT_EQ(at(1).voltage_min, 0.7);
    EXPECT_EQ(at(1).voltage_max, 0.9);
    EXPECT_EQ(at(2).voltage, 0.8);
    EXPECT_EQ(at(2).voltage_max, 0.9);
    EXPECT_TRUE(at(3).is_off);
    f.ok("add_supply_state VDD -state {low 0.8}");
    EXPECT_TRUE(at(4).net.valid()) << "add_supply_state means the net";
    EXPECT_EQ(f.error("add_port_state VDD -state {low 0.6}"), "UPF-012");
    EXPECT_EQ(f.error("add_port_state VDD -state {x 0.9 0.8}"), "UPF-003");
    EXPECT_EQ(f.error("add_port_state VDD -state {x}"), "UPF-003");
    EXPECT_EQ(f.error("add_port_state VDD -state {x 1 2 3 4}"), "UPF-003");
}

TEST(States, Tables)
{
    States f;
    f.ok({"create_pst t -supplies {VDD SS.ground}", "add_pst_state run -pst t -state {low *}"});
    const auto &table = *f.root().get_upf_pst(f.root().get_upf_pst_by_name("t"));
    EXPECT_EQ(table.supplies, (Names{"VDD", "SS.ground"}));
    EXPECT_EQ(f.root().get_upf_pst_state(f.root().get_upf_pst_states(f.root().get_upf_pst_by_name("t")).at(0))->supply_states, (Names{"low", "*"}));
    EXPECT_EQ(f.error("add_pst_state two -pst t -state {low}"), "UPF-003");
    EXPECT_EQ(f.error("add_pst_state run -pst t -state {low low}"), "UPF-012");
    EXPECT_EQ(f.error("add_pst_state run -pst none -state {low}"), "UPF-011");
    EXPECT_EQ(f.error("create_pst t -supplies VDD"), "UPF-012");
}

TEST(States, SupplySetStates)
{
    States f;
    f.ok("add_power_state SS -state {ON -supply_expr {power == {FULL_ON 0.81 0.9 0.99} && ground == {FULL_ON 0}} -logic_expr {!iso_en} -simstate NORMAL} "
         "-state {OFF -supply_expr {power != FULL_ON} -simstate CORRUPT}");
    EXPECT_EQ(f.state("SS.ON").supply_set, f.root().get_upf_supply_set_by_name("SS"));
    EXPECT_EQ(f.state("SS.ON").simstate, "NORMAL");
    ASSERT_EQ(f.terms("SS.ON").size(), 2u);
    EXPECT_EQ(f.term("SS.ON", 0).object_name, "SS.power");
    EXPECT_TRUE(f.term("SS.ON", 0).function.valid());
    EXPECT_EQ(f.term("SS.ON", 0).status, le::UpfSupplyStatus::FULL_ON);
    EXPECT_EQ(f.term("SS.ON", 0).voltage, 0.9);
    EXPECT_EQ(f.term("SS.ON", 0).voltage_min, 0.81);
    EXPECT_EQ(f.term("SS.ON", 1).voltage, 0.0);
    EXPECT_TRUE(f.term("SS.OFF", 0).negated);
    EXPECT_EQ(f.warned("UPF-015"), 0u);
}

TEST(States, BothSpellingsOfAState)
{
    States f;
    f.ok({"add_power_state SS -state A {-supply_expr {power == {FULL_ON, 0.9}} -illegal}", "add_power_state SS -state B -supply_expr {power == OFF} -simstate CORRUPT",
          "add_power_state SS -state C {}"});
    EXPECT_EQ(f.term("SS.A", 0).voltage, 0.9);
    EXPECT_TRUE(f.state("SS.A").illegal);
    EXPECT_EQ(f.term("SS.B", 0).status, le::UpfSupplyStatus::OFF);
    EXPECT_TRUE(f.terms("SS.C").empty());
}

TEST(States, DomainStatesNameOtherStates)
{
    States f;
    f.ok({"add_power_state SS -state {ON -supply_expr {power == {FULL_ON 0.9}}}", "add_power_state -domain PD -state {RUN -logic_expr {SS == ON && iso_en == 0}}",
          "add_power_state PD -state {IDLE -logic_expr {primary == ON} -supply_expr {primary.power == FULL_ON}}"});
    ASSERT_EQ(f.terms("PD.RUN").size(), 1u) << "a signal isn't a term";
    EXPECT_FALSE(f.term("PD.RUN", 0).is_supply);
    EXPECT_EQ(f.term("PD.RUN", 0).supply_set, f.root().get_upf_supply_set_by_name("SS"));
    EXPECT_EQ(f.term("PD.RUN", 0).state, "ON");
    EXPECT_EQ(f.term("PD.IDLE", 0).object_name, "PD.primary.power");
    EXPECT_EQ(f.term("PD.IDLE", 1).object_name, "PD.primary");
}

TEST(States, UpdateNarrowsAState)
{
    States f;
    f.ok({"add_power_state SS -state {ON -supply_expr {power == FULL_ON}}",
          "add_power_state SS -update -state {ON -supply_expr {power == {FULL_ON 0.9}}}", "add_power_state SS -state {ON -update -logic_expr {!iso_en}}"});
    EXPECT_EQ(f.state("SS.ON").supply_expression, "power == FULL_ON && power == {FULL_ON 0.9}");
    EXPECT_EQ(f.state("SS.ON").logic_expression, "!iso_en");
    EXPECT_EQ(f.terms("SS.ON").size(), 2u);
    EXPECT_EQ(f.root().get_upf_state_term_ids().size(), 2u) << "the terms before the updates are gone";
    EXPECT_EQ(f.error("add_power_state SS -state {ON}"), "UPF-012");
}

TEST(States, AnExpressionThatIsntUnderstoodIsKeptAsText)
{
    States f;
    f.ok("add_power_state SS -state {ON -supply_expr {power == FULL_ON || ground == OFF}}");
    EXPECT_TRUE(f.terms("SS.ON").empty());
    EXPECT_EQ(f.state("SS.ON").supply_expression, "power == FULL_ON || ground == OFF");
    EXPECT_EQ(f.warned("UPF-015"), 1u);
    f.ok("add_power_state SS -state {X -supply_expr {power == {FULL_ON high}}}");
    EXPECT_TRUE(f.terms("SS.X").empty());
    EXPECT_EQ(f.warned("UPF-015"), 2u);
}

TEST(States, Errors)
{
    States f;
    EXPECT_EQ(f.error("add_power_state SS -state {ON -supply_expr {VNONE == FULL_ON}}"), "UPF-011");
    EXPECT_EQ(f.error("add_power_state NONE -state {ON}"), "UPF-011");
    EXPECT_EQ(f.error("add_power_state -domain SS -state {ON}"), "UPF-011");
    EXPECT_EQ(f.error("add_power_state SS -state {ON -supply {a}}"), "UPF-002");
    EXPECT_EQ(f.error("add_power_state -state {ON}"), "UPF-004");
    EXPECT_EQ(f.error("add_power_state SS -state"), "UPF-004");
    EXPECT_EQ(f.error("add_power_state SS"), "UPF-004");
    f.ok("add_power_state SS -complete -update");
    EXPECT_EQ(f.error("add_power_state -supply -domain SS -state {ON}"), "UPF-005");
}

TEST(States, Variation)
{
    States f;
    f.ok("set_variation -supply {VDD SS} -range {1.05 0.95}");
    const auto &data = *f.root().get_upf_variation(f.root().get_upf_power_intent_variations(f.id()).at(0));
    EXPECT_EQ(data.supplies, (Names{"VDD", "SS"}));
    EXPECT_EQ(data.range, (std::vector{0.95, 1.05}));
    EXPECT_EQ(f.error("set_variation -supply {VDD} -range {high}"), "UPF-003");
}
