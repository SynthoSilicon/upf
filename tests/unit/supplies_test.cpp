#include "fixture.hpp"

using namespace upf::test;

namespace
{
    upf::Supply net(Fixture &f, const std::string &name) { return f.root().get_upf_supply_net_by_name(name); }

    upf::Supply resolved(Fixture &f, const std::string &function)
    {
        const upf::Supply supply = upf::find_supply(f.root(), function);
        const auto *id = std::get_if<le::UpfSupplyFunctionId>(&supply);
        return id ? upf::resolve_function(f.root(), *id) : upf::Supply();
    }
}

TEST(Supplies, PortsAndNetsOfOneNameAreDifferent)
{
    Fixture f;
    f.ok({"create_supply_port VDD -direction out", "create_supply_net VDD", "connect_supply_net VDD -ports VDD"});
    const auto port = f.root().get_upf_supply_port_by_name("VDD");
    EXPECT_EQ(upf::find_supply(f.root(), "VDD"), upf::Supply(port));
    ASSERT_EQ(f.root().get_upf_power_intent_connections(f.id()).size(), 1u);
    const le::UpfSupplyConnectionData &connection = *f.root().get_upf_supply_connection(f.root().get_upf_power_intent_connections(f.id())[0]);
    EXPECT_EQ(upf::Supply(connection.net), net(f, "VDD"));
    EXPECT_EQ(connection.to_ports, std::vector{port});
    EXPECT_EQ(f.root().get_upf_supply_port(port)->direction, le::UpfDirection::OUT);
    EXPECT_EQ(f.error("create_supply_port VDD"), "UPF-012");
    EXPECT_EQ(f.error("create_supply_net VDD"), "UPF-012");
}

TEST(Supplies, ReuseAddsADomain)
{
    Fixture f;
    f.ok({"create_power_domain A -elements u_core", "create_power_domain B -elements u_aon", "create_supply_net VDD -domain A -resolve parallel",
          "create_supply_net VDD -domain B -reuse"});
    const auto &data = *f.root().get_upf_supply_net(f.root().get_upf_supply_net_by_name("VDD"));
    EXPECT_EQ(data.domains.size(), 2u);
    EXPECT_EQ(data.resolution, "parallel");
    EXPECT_EQ(f.error("create_supply_net NEW -domain B -reuse"), "UPF-011");
}

TEST(Supplies, FunctionsFollowSets)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "create_supply_net VDD2", "create_supply_set A -function {power VDD}", "create_supply_set B -function {power A.power}",
          "create_power_domain PD", "associate_supply_set B -handle PD.primary"});
    EXPECT_EQ(resolved(f, "B.power"), net(f, "VDD"));
    const auto primary = f.root().get_upf_supply_set_by_name("PD.primary");
    EXPECT_EQ(upf::resolve_function(f.root(), upf::find_function(f.root(), primary, "power").value()), net(f, "VDD"));
    // A set that stands for another has that one's supplies.
    EXPECT_EQ(f.error("create_supply_set PD.primary -update -function {power VDD2}"), "UPF-013");
    EXPECT_EQ(f.error("create_supply_set A -update -function {power VDD2}"), "UPF-013");
    f.ok("create_supply_set A -update -function {power VDD}");
}

TEST(Supplies, AFunctionNamedFirstIsResolvedLater)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "create_supply_set A", "create_supply_set B -function {power A.power}"});
    EXPECT_EQ(resolved(f, "B.power"), upf::find_supply(f.root(), "A.power")) << "no net yet";
    f.ok("create_supply_set A -update -function {power VDD}");
    EXPECT_EQ(resolved(f, "B.power"), net(f, "VDD"));
}

TEST(Supplies, LoopsAreRefused)
{
    Fixture f;
    f.ok({"create_supply_set A", "create_supply_set B -function {power A.power}", "create_power_domain P -elements u_core", "create_power_domain Q -elements u_aon",
          "associate_supply_set P.primary -handle Q.primary"});
    EXPECT_EQ(f.error("create_supply_set A -update -function {power B.power}"), "UPF-013");
    EXPECT_EQ(f.error("associate_supply_set Q.primary -handle P.primary"), "UPF-013");
    EXPECT_EQ(f.error("associate_supply_set P.primary -handle P.primary"), "UPF-013");
}

TEST(Supplies, ALoopThroughTwoFunctionsIsRefused)
{
    Fixture f;
    f.ok({"create_power_domain P", "create_supply_set A -function {power P.primary.ground} -function {ground P.primary.power}"});
    EXPECT_EQ(f.error("associate_supply_set A -handle P.primary"), "UPF-013");
    EXPECT_EQ(resolved(f, "A.power"), upf::find_supply(f.root(), "P.primary.ground")) << "nothing was joined";
}

TEST(Supplies, ConnectionsToPins)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "connect_supply_net VDD -ports {u_aon/u_ls/VDDL u_aon/u_ls/VDD}",
          "connect_supply_net VDD -pg_type {{primary_power backup_power} {u_core r_out}}"});
    const auto &pins = *f.root().get_upf_supply_connection(f.root().get_upf_power_intent_connections(f.id())[0]);
    EXPECT_EQ(names(f.root(), pins.pin_cells), (Names{"u_aon/u_ls", "u_aon/u_ls"}));
    EXPECT_EQ(pins.pin_names, (Names{"VDDL", "VDD"}));
    const auto &types = *f.root().get_upf_supply_connection(f.root().get_upf_power_intent_connections(f.id())[1]);
    EXPECT_EQ(types.pg_types, (Names{"primary_power", "backup_power"}));
    EXPECT_EQ(names(f.root(), types.cells), (Names{"u_core", "r_out"}));
    EXPECT_EQ(f.error("connect_supply_net VDD -ports u_core/VDD"), "UPF-010") << "a block's supply port must exist";
    EXPECT_EQ(f.error("connect_supply_net VDD -pg_type primary_power"), "UPF-004");
    EXPECT_EQ(f.error("connect_supply_net NONE -ports VDD"), "UPF-011");
}

TEST(Supplies, ConnectingASet)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "create_supply_set SS -function {power VDD}", "create_power_domain PD", "connect_supply_set PD.primary",
          "connect_supply_set SS -elements {u_core} -exclude_elements {u_core/r1} -connect {power {primary_power}}", "connect_supply_set SS"});
    const auto at = [&](std::size_t i) -> const le::UpfSupplyConnectionData & { return *f.root().get_upf_supply_connection(f.root().get_upf_power_intent_connections(f.id())[i]); };
    ASSERT_EQ(f.root().get_upf_power_intent_connections(f.id()).size(), 5u);
    EXPECT_EQ(at(0).supply, "PD.primary.power");
    EXPECT_EQ(at(0).pg_types, Names{"primary_power"});
    EXPECT_TRUE(at(0).domain.valid());
    EXPECT_FALSE(at(0).whole_scope);
    EXPECT_EQ(at(1).supply, "PD.primary.ground");
    EXPECT_EQ(names(f.root(), at(2).cells), Names{"u_core"});
    EXPECT_EQ(names(f.root(), at(2).excluded_cells), Names{"u_core/r1"});
    EXPECT_TRUE(at(3).whole_scope);
}

TEST(Supplies, PowerSwitch)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "create_supply_net VSW", "create_logic_net ack",
          "create_power_switch SW -input_supply_port {vin VDD} -output_supply_port {vout VSW} -control_port {sleep iso_en} -ack_port {done ack sleep} "
          "-ack_delay {done 2ns} -on_state {on vin !sleep} -off_state {off sleep}"});
    const auto id = f.root().get_upf_power_switch_by_name("SW");
    const auto &data = *f.root().get_upf_power_switch(id);
    const auto controls = f.root().get_upf_power_switch_controls(id);
    const auto states = f.root().get_upf_power_switch_states(id);
    ASSERT_EQ(data.input_ports.size(), 1u);
    EXPECT_EQ(f.root().get_upf_supply_port(data.input_ports[0])->name, "SW/vin");
    EXPECT_EQ(f.root().get_upf_supply_port(data.output_port)->name, "SW/vout");
    ASSERT_EQ(controls.size(), 2u);
    const auto &sleep = *f.root().get_upf_control_signal(controls[0]);
    EXPECT_EQ(f.root().get_net(sleep.net.id)->name, "iso_en");
    EXPECT_NEAR(f.root().get_upf_control_signal(controls[1])->delay.value(), 2e-9, 1e-18);
    ASSERT_EQ(states.size(), 2u);
    EXPECT_EQ(f.root().get_upf_switch_state(states[0])->input_port, data.input_ports[0]);
    EXPECT_EQ(f.root().get_upf_switch_state(states[1])->kind, le::UpfSwitchStateKind::OFF);
    EXPECT_EQ(f.root().get_upf_power_intent_connections(f.id()).size(), 2u) << "its ports are connected to its nets";
    EXPECT_EQ(f.error("create_power_switch S2 -input_supply_port {i VDD} -output_supply_port {o VSW} -on_state {on nope 1}"), "UPF-011");
    EXPECT_FALSE(f.root().get_upf_power_switch_by_name("S2").valid()) << "a failed command leaves nothing";
    EXPECT_EQ(f.error("create_power_switch S2 -input_supply_port {i VDD} -output_supply_port {o VSW} -instances nope"), "UPF-010");
}

TEST(Supplies, LogicNetsAndPorts)
{
    Fixture f;
    f.ok({"create_logic_net en", "create_logic_port en_p -direction out", "connect_logic_net en -ports {en_p u_aon/iso_en}"});
    EXPECT_EQ(f.root().get_upf_logic_net(f.root().get_upf_logic_net_by_name("en"))->connected_to, (Names{"en_p", "u_aon/iso_en"}));
    f.ok("connect_logic_net en -ports {r_out/D clk}");
    const auto &net = *f.root().get_upf_logic_net(f.root().get_upf_logic_net_by_name("en"));
    ASSERT_EQ(net.nets.size() + net.pins.size() + net.ports.size(), 3u) << "all but the UPF port are in the design";
    EXPECT_EQ(f.root().get_pin(net.pins.at(0).id)->name, "D");
    EXPECT_EQ(f.error("connect_logic_net en -ports nope"), "UPF-010");
    EXPECT_EQ(f.error("connect_logic_net no -ports en_p"), "UPF-011");
}
