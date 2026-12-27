#pragma once
// The arguments of UPF commands: options with typed values, and positional
// arguments. Option names are taken as the standard spells them, in full.

#include "upf/util/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace upf::reader
{
    enum class Type
    {
        flag,      // no value
        text,      // one word
        boolean,   // a word that is a boolean; true when the next word isn't one
        list,      // a Tcl list
        attribute, // {name value}, or name and value as two words
    };

    struct Option
    {
        std::string name; // with its dash
        Type type = Type::text;
        bool repeatable = false;
        bool required = false;
        /// @brief The standard has it, but nothing here uses it (UPF-008).
        bool unused = false;
    };

    struct Positional
    {
        std::string name;
        bool required = true;
    };

    struct Spec
    {
        std::vector<Option> options;
        std::vector<Positional> positionals;
        /// @brief The command parses its words itself.
        bool raw = false;
    };

    class Args
    {
    public:
        bool has(std::string_view name) const;
        /// @brief An option's or positional's word; empty if it wasn't given.
        std::string text(std::string_view name) const;
        /// @brief A flag or boolean; false if it wasn't given.
        bool flag(std::string_view name) const;
        /// @brief The value of a list option.
        std::vector<std::string> list(std::string_view name) const;
        /// @brief Every value of a repeatable list option, in order.
        std::vector<std::vector<std::string>> lists(std::string_view name) const;
        /// @brief The first of `names` that was given, or an empty string.
        std::string_view first_of(std::initializer_list<std::string_view> names) const;
        const std::vector<std::string> &unused() const { return unused_; }

    private:
        friend Result<Args> parse(const Spec &, std::span<const std::string>);
        struct Value
        {
            std::string text;
            std::vector<std::string> list;
        };
        const Value *find(std::string_view name) const;
        std::vector<std::pair<std::string, Value>> values_;
        std::vector<std::string> unused_;
    };

    /// @brief Parses `words` (the command name first): UPF-002 for an unknown
    /// option, 003 a bad value, 004 something missing, 005 something given
    /// twice or too much.
    Result<Args> parse(const Spec &spec, std::span<const std::string> words);

    std::optional<double> to_number(std::string_view text);
    std::optional<bool> to_bool(std::string_view text);
    std::string lower(std::string_view text);
}
