#include "reader/args.hpp"

#include "upf/util/tcl_list.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>

namespace upf::reader
{
    std::string lower(std::string_view text)
    {
        std::string out(text);
        std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    std::optional<double> to_number(std::string_view text)
    {
        if (text.starts_with('+'))
            text.remove_prefix(1);
        double value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value))
            return std::nullopt;
        return value;
    }

    std::optional<bool> to_bool(std::string_view text)
    {
        const std::string word = lower(text);
        if (word == "true" || word == "1" || word == "yes" || word == "on")
            return true;
        if (word == "false" || word == "0" || word == "no" || word == "off")
            return false;
        return std::nullopt;
    }

    const Args::Value *Args::find(std::string_view name) const
    {
        const auto it = std::ranges::find(values_, name, [](const auto &entry) -> std::string_view { return entry.first; });
        return it == values_.end() ? nullptr : &it->second;
    }

    bool Args::has(std::string_view name) const { return find(name) != nullptr; }

    std::string Args::text(std::string_view name) const
    {
        const Value *value = find(name);
        return value ? value->text : std::string();
    }

    bool Args::flag(std::string_view name) const
    {
        const Value *value = find(name);
        return value && to_bool(value->text).value_or(false);
    }

    std::vector<std::string> Args::list(std::string_view name) const
    {
        const Value *value = find(name);
        return value ? value->list : std::vector<std::string>{};
    }

    std::vector<std::vector<std::string>> Args::lists(std::string_view name) const
    {
        std::vector<std::vector<std::string>> out;
        for (const auto &[key, value] : values_)
            if (key == name)
                out.push_back(value.list);
        return out;
    }

    std::string_view Args::first_of(std::initializer_list<std::string_view> names) const
    {
        for (const std::string_view name : names)
            if (has(name))
                return name;
        return {};
    }

    Result<Args> parse(const Spec &spec, std::span<const std::string> words)
    {
        Args args;
        const std::string &command = words[0];
        std::size_t positional = 0;
        for (std::size_t i = 1; i < words.size(); ++i)
        {
            const std::string &word = words[i];
            const auto option = std::ranges::find(spec.options, word, &Option::name);
            if (option == spec.options.end())
            {
                if (word.size() > 1 && word[0] == '-' && !to_number(word))
                    return fail("UPF-002", std::format("{}: unknown option {}", command, word));
                if (positional >= spec.positionals.size())
                    return fail("UPF-005", std::format("{}: unexpected argument '{}'", command, word));
                args.values_.emplace_back(spec.positionals[positional++].name, Args::Value{.text = word, .list = {}});
                continue;
            }
            if (!option->repeatable && args.has(option->name))
                return fail("UPF-005", std::format("{}: {} is given twice", command, option->name));
            if (option->unused && !std::ranges::contains(args.unused_, option->name))
                args.unused_.push_back(option->name);
            Args::Value value{.text = "1", .list = {}};
            const bool more = i + 1 < words.size();
            if (option->type == Type::boolean)
            {
                if (more && to_bool(words[i + 1]))
                    value.text = words[++i];
            }
            else if (option->type != Type::flag)
            {
                if (!more)
                    return fail("UPF-004", std::format("{}: {} needs a value", command, option->name));
                value.text = words[++i];
                if (option->type != Type::text)
                {
                    auto list = util::split_tcl_list(value.text);
                    if (!list)
                        return fail("UPF-003", std::format("{} {}: '{}' isn't a well-formed list", command, option->name, value.text));
                    value.list = std::move(*list);
                }
                if (option->type == Type::attribute)
                {
                    if (value.list.size() == 1 && i + 1 < words.size())
                        value.list.push_back(words[++i]);
                    if (value.list.size() != 2)
                        return fail("UPF-003", std::format("{} {}: expected a name and a value", command, option->name));
                }
            }
            args.values_.emplace_back(option->name, std::move(value));
        }
        for (const Option &option : spec.options)
            if (option.required && !args.has(option.name))
                return fail("UPF-004", std::format("{}: {} is required", command, option.name));
        for (std::size_t i = positional; i < spec.positionals.size(); ++i)
            if (spec.positionals[i].required)
                return fail("UPF-004", std::format("{}: missing argument {}", command, spec.positionals[i].name));
        return args;
    }
}
