#pragma once
// The conditions of power states: `power == {FULL_ON 0.9} && ground == {FULL_ON 0}`.

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace upf::reader
{
    /// @brief `name == value` or `name != value`; a value in braces is several words.
    struct Comparison
    {
        std::string name;
        bool negated = false;
        std::vector<std::string> value;
    };

    /// @brief The conditions joined by && in `text`, those that aren't
    /// comparisons left out and counted in `others`; nullopt if they're
    /// joined by anything else, or a brace is unmatched.
    struct Conjunction
    {
        std::vector<Comparison> comparisons;
        int others = 0;
    };
    std::optional<Conjunction> parse_conjunction(std::string_view text);

    /// @brief Both conditions: each in parentheses if it needs them.
    std::string both(const std::string &first, const std::string &second);
}
