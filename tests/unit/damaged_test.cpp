// Damaged commands: whatever they say, they fail with a message or run, and
// a failed one changes nothing.

#include "fixture.hpp"

#include <fstream>
#include <random>
#include <sstream>

using namespace upf::test;

namespace
{
    // mv.upf's commands, one per line (its loop written out), and more.
    std::vector<std::string> commands()
    {
        std::ifstream in(data_dir / "upf/commands.txt");
        std::vector<std::string> out;
        for (std::string line; std::getline(in, line);)
            if (!line.empty())
                out.push_back(line);
        return out;
    }

    std::string damage(std::string line, const std::vector<std::string> &all, std::mt19937 &random)
    {
        const auto below = [&](std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(random); };
        static constexpr std::string_view bytes = "{}[]()\"\\ -/.*$&|=!',`0\t\x01\xff";
        for (std::size_t edits = 1 + below(3); edits > 0 && !line.empty(); --edits)
        {
            const std::size_t at = below(line.size());
            switch (below(6))
            {
            case 0:
                line.erase(at, 1 + below(8));
                break;
            case 1:
                line.insert(at, 1, bytes[below(bytes.size())]);
                break;
            case 2:
                line[at] = bytes[below(bytes.size())];
                break;
            case 3:
                line.resize(at);
                break;
            case 4: // one more word from another command
            {
                std::istringstream words(all[below(all.size())]);
                std::string word;
                for (std::size_t n = 1 + below(6); n > 0 && words >> word; --n)
                    ;
                line.insert(at, " " + word + " ");
                break;
            }
            default:
                line.insert(at, line.substr(below(line.size()), 1 + below(20)));
            }
        }
        return line;
    }
}

TEST(Damaged, CommandsRunOrFailWithAMessage)
{
    const auto all = commands();
    ASSERT_GT(all.size(), 40u);
    int failed = 0, ran = 0;
    for (unsigned seed = 0; seed < 300; ++seed)
    {
        std::mt19937 random(seed);
        Fixture f;
        for (const std::string &line : all)
        {
            const bool whole = random() % 2 == 0;
            const std::string text = whole ? line : damage(line, all, random);
            const std::size_t objects = f.root().get_upf_supply_function_ids().size() + f.root().get_upf_control_signal_ids().size() + f.root().get_upf_state_term_ids().size();
            const auto done = f.run(text);
            if (done)
            {
                ++ran;
                continue;
            }
            ++failed;
            EXPECT_TRUE(done.error().id.starts_with("UPF-0")) << text;
            EXPECT_FALSE(done.error().text.empty()) << text;
            EXPECT_EQ(f.root().get_upf_supply_function_ids().size() + f.root().get_upf_control_signal_ids().size() + f.root().get_upf_state_term_ids().size(), objects)
                << text;
        }
        // What was read is still sound: every function resolves, and undo takes it all back.
        for (const auto id : f.root().get_upf_supply_function_ids())
            (void)upf::resolve_function(f.root(), id);
        while (upf::find_intent(f.root()))
            ASSERT_TRUE(f.session.write().undo().value_or(false));
    }
    EXPECT_GT(failed, 200);
    EXPECT_GT(ran, 200);
}

TEST(Damaged, EveryCommandWithoutArguments)
{
    Fixture f;
    for (const std::string &name : upf::command_names())
    {
        const auto done = f.run(name);
        EXPECT_TRUE(done || done.error().id == "UPF-004") << name << ": " << done.error().id;
    }
}

TEST(Damaged, HugeRangesArentExpanded)
{
    Fixture f;
    EXPECT_EQ(f.error("create_power_domain PD -elements {clk[2000000000:0]}"), "UPF-010");
    EXPECT_EQ(f.error("create_power_domain PD -elements {clk[99999999999999999999:0]}"), "UPF-010");
}

TEST(Damaged, DeepNestingIsRead)
{
    Fixture f;
    f.ok("create_supply_set SS");
    const std::string deep(20000, '(');
    const std::string line = "add_power_state SS -state {ON -supply_expr {" + deep + "power == OFF" + std::string(20000, ')') + "}}";
    f.ok(line);
    EXPECT_EQ(f.warned("UPF-015"), 1u) << "kept as text";
}
