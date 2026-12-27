#include "reader/expression.hpp"

#include <gtest/gtest.h>

using upf::reader::both;
using upf::reader::parse_conjunction;
using Words = std::vector<std::string>;

TEST(Expression, ReadsComparisonsJoinedByAnd)
{
    const auto parsed = parse_conjunction("(power == {FULL_ON 0.9}) && (ground == `{FULL_ON, 0} && SS.nwell != OFF)");
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->others, 0);
    ASSERT_EQ(parsed->comparisons.size(), 3u);
    EXPECT_EQ(parsed->comparisons[0].name, "power");
    EXPECT_EQ(parsed->comparisons[0].value, (Words{"FULL_ON", "0.9"}));
    EXPECT_FALSE(parsed->comparisons[0].negated);
    EXPECT_EQ(parsed->comparisons[1].value, (Words{"FULL_ON", "0"}));
    EXPECT_EQ(parsed->comparisons[2].name, "SS.nwell");
    EXPECT_TRUE(parsed->comparisons[2].negated);
}

TEST(Expression, AcceptsVerilogListsAndRanges)
{
    const auto parsed = parse_conjunction("power=='{FULL_ON,0.8,0.9,1.0}");
    ASSERT_TRUE(parsed);
    ASSERT_EQ(parsed->comparisons.size(), 1u);
    EXPECT_EQ(parsed->comparisons[0].value, (Words{"FULL_ON", "0.8", "0.9", "1.0"}));
}

TEST(Expression, CountsWhatIsntAComparison)
{
    const auto parsed = parse_conjunction("sleep && !reset && SS == ON && !(a == b)");
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->comparisons.size(), 1u);
    EXPECT_EQ(parsed->others, 3);
    EXPECT_TRUE(parse_conjunction("").value().comparisons.empty());
}

TEST(Expression, RefusesOrAndUnmatchedBrackets)
{
    for (const char *text : {"a == ON || b == ON", "(a == ON || b == ON) && c == ON", "(a == ON", "a == ON)", "a == {ON", "a == (ON}", "a ==", "&&", "a == b &&",
                             "a == {}"})
        EXPECT_FALSE(parse_conjunction(text)) << text;
}

TEST(Expression, JoinsWithAnd)
{
    EXPECT_EQ(both("", "a == ON"), "a == ON");
    EXPECT_EQ(both("a == ON", ""), "a == ON");
    EXPECT_EQ(both("a == ON", "b || c"), "a == ON && (b || c)");
}
