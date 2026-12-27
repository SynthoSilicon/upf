#include "fixture.hpp"

using namespace upf::test;

namespace
{
    const le::UpfPowerDomainData &domain(Fixture &f, std::string_view name) { return *f.root().get_upf_power_domain(f.root().get_upf_power_domain_by_name(std::string(name))); }
}

TEST(Domains, ElementsAndExclusions)
{
    Fixture f;
    f.ok("create_power_domain PD -elements {u_core r_out/D clk} -exclude_elements {u_core/b1} -atomic");
    const auto &pd = domain(f, "PD");
    EXPECT_FALSE(pd.includes_top);
    EXPECT_TRUE(pd.atomic);
    EXPECT_EQ(names(f.root(), pd.cells), Names{"u_core"});
    EXPECT_EQ(names(f.root(), pd.excluded_cells), Names{"u_core/b1"});
    ASSERT_EQ(pd.pins.size(), 1u);
    EXPECT_EQ(f.root().get_pin(pd.pins[0].id)->name, "D");
    ASSERT_EQ(pd.ports.size(), 1u);
    EXPECT_EQ(f.root().get_port(pd.ports[0].id)->name, "clk");
}

TEST(Domains, WithoutElementsItIsTheWholeScope)
{
    Fixture f;
    f.ok({"create_power_domain TOP", "create_power_domain CORE -scope u_core", "create_power_domain AON -elements {.} -scope u_aon",
          "create_power_domain PART -include_scope -elements {u_core}", "create_power_domain LATER -elements {}"});
    EXPECT_TRUE(domain(f, "TOP").includes_top);
    EXPECT_FALSE(domain(f, "u_core/CORE").includes_top);
    EXPECT_EQ(names(f.root(), domain(f, "u_core/CORE").cells), Names{"u_core"});
    EXPECT_EQ(names(f.root(), domain(f, "u_aon/AON").cells), Names{"u_aon"});
    EXPECT_TRUE(domain(f, "PART").includes_top);
    EXPECT_EQ(names(f.root(), domain(f, "PART").cells), Names{"u_core"});
    EXPECT_FALSE(domain(f, "LATER").includes_top);
}

TEST(Domains, UpdateAdds)
{
    Fixture f;
    f.ok({"create_power_domain PD -elements {u_core}", "create_power_domain PD -update -elements {u_aon} -exclude_elements {u_aon/u_ls}"});
    EXPECT_EQ(names(f.root(), domain(f, "PD").cells), (Names{"u_core", "u_aon"}));
    EXPECT_EQ(domain(f, "PD").excluded_cells.size(), 1u);
    EXPECT_EQ(f.error("create_power_domain PD"), "UPF-012");
    EXPECT_EQ(f.error("create_power_domain NONE -update"), "UPF-011");
    EXPECT_EQ(f.error("create_power_domain X -elements {u_gone}"), "UPF-010");
}

TEST(Domains, PrimarySupplies)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "create_supply_net VSS", "create_supply_net VDD2", "create_power_domain PD",
          "set_domain_supply_net PD -primary_power_net VDD -primary_ground_net VSS"});
    const auto power = std::get<le::UpfSupplyFunctionId>(upf::find_supply(f.root(), "PD.primary.power"));
    EXPECT_EQ(upf::resolve_function(f.root(), power), upf::Supply(f.root().get_upf_supply_net_by_name("VDD")));
    EXPECT_EQ(f.error("set_domain_supply_net PD -primary_power_net VDD2 -primary_ground_net VSS"), "UPF-013");
    EXPECT_EQ(f.root().get_upf_power_domain_supply_sets(f.root().get_upf_power_domain_by_name("PD")).size(), 1u);
}

TEST(Domains, SuppliesByHandle)
{
    Fixture f;
    f.ok({"create_supply_net VDD", "create_supply_set SS -function {power VDD}", "create_supply_set MORE",
          "create_power_domain PD -supply {primary SS} -supply {backup} -supply {extra_supplies_0 MORE}"});
    const auto primary = f.root().get_upf_supply_set_by_name("PD.primary");
    EXPECT_EQ(f.root().get_upf_supply_set(primary)->same_as, f.root().get_upf_supply_set_by_name("SS"));
    EXPECT_TRUE(f.root().get_upf_supply_set_by_name("PD.backup").valid());
    EXPECT_EQ(domain(f, "PD").available_supplies, Names{"MORE"});
    const auto power = upf::find_function(f.root(), primary, "power");
    ASSERT_TRUE(power);
    EXPECT_EQ(upf::resolve_function(f.root(), *power), upf::Supply(f.root().get_upf_supply_net_by_name("VDD")));
}
