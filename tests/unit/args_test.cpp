#include "reader/args.hpp"

#include <gtest/gtest.h>

using namespace upf::reader;

namespace
{
    const Spec spec{.options = {{"-flag", Type::flag},
                                {"-text"},
                                {"-on", Type::boolean},
                                {"-list", Type::list},
                                {.name = "-many", .type = Type::list, .repeatable = true},
                                {.name = "-attribute", .type = Type::attribute, .repeatable = true},
                                {.name = "-old", .unused = true}},
                    .positionals = {{"name"}, {"more", false}}};

    upf::Result<Args> parsed(std::vector<std::string> words)
    {
        words.insert(words.begin(), "cmd");
        return parse(spec, words);
    }

    std::string error(std::vector<std::string> words)
    {
        const auto args = parsed(std::move(words));
        return args ? "" : args.error().id;
    }
}

TEST(Args, ReadsEveryType)
{
    const auto args = parsed({"n", "-flag", "-text", "t", "-on", "false", "-list", "a {b c}", "-many", "x", "-many", "y z", "-attribute", "k v", "-attribute",
                              "k2", "v2", "-old", "z"});
    ASSERT_TRUE(args);
    EXPECT_EQ(args->text("name"), "n");
    EXPECT_FALSE(args->has("more"));
    EXPECT_TRUE(args->flag("-flag"));
    EXPECT_EQ(args->text("-text"), "t");
    EXPECT_TRUE(args->has("-on"));
    EXPECT_FALSE(args->flag("-on"));
    EXPECT_EQ(args->list("-list"), (std::vector<std::string>{"a", "b c"}));
    EXPECT_EQ(args->lists("-many"), (std::vector<std::vector<std::string>>{{"x"}, {"y", "z"}}));
    EXPECT_EQ(args->lists("-attribute"), (std::vector<std::vector<std::string>>{{"k", "v"}, {"k2", "v2"}}));
    EXPECT_EQ(args->unused(), std::vector<std::string>{"-old"});
}

TEST(Args, ABooleanWithoutAValueIsTrueAndLeavesTheNextWord)
{
    const auto args = parsed({"-on", "n"});
    ASSERT_TRUE(args);
    EXPECT_TRUE(args->flag("-on"));
    EXPECT_EQ(args->text("name"), "n");
}

TEST(Args, Errors)
{
    EXPECT_EQ(error({"n", "-tex", "t"}), "UPF-002");
    EXPECT_EQ(error({"n", "-list", "{a"}), "UPF-003");
    EXPECT_EQ(error({"n", "-attribute", "k"}), "UPF-003");
    EXPECT_EQ(error({"n", "-text"}), "UPF-004");
    EXPECT_EQ(error({}), "UPF-004");
    EXPECT_EQ(error({"n", "-text", "a", "-text", "b"}), "UPF-005");
    EXPECT_EQ(error({"n", "m", "o"}), "UPF-005");
    EXPECT_EQ(error({"-5"}), "") << "a negative number isn't an option";
}

TEST(Args, Numbers)
{
    EXPECT_EQ(to_number("0.72"), 0.72);
    EXPECT_EQ(to_number("+1e-3"), 1e-3);
    for (const char *text : {"", "0.72V", "nan", "inf", "0x10", "1 2"})
        EXPECT_FALSE(to_number(text)) << text;
}
