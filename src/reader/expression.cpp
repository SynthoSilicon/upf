#include "reader/expression.hpp"

#include <cctype>

namespace upf::reader
{
    namespace
    {
        std::string_view trimmed(std::string_view text)
        {
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
                text.remove_prefix(1);
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
                text.remove_suffix(1);
            return text;
        }

        // Splits at each `mark` outside brackets; nullopt if brackets don't match.
        std::optional<std::vector<std::string_view>> split(std::string_view text, std::string_view mark)
        {
            std::vector<std::string_view> out;
            std::string open;
            std::size_t start = 0;
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                const char c = text[i];
                if (c == '(' || c == '{' || c == '[')
                    open += c;
                else if (c == ')' || c == '}' || c == ']')
                {
                    if (open.empty() || open.back() != (c == ')' ? '(' : c == '}' ? '{' : '['))
                        return std::nullopt;
                    open.pop_back();
                }
                else if (open.empty() && text.substr(i).starts_with(mark))
                {
                    out.push_back(text.substr(start, i - start));
                    i += mark.size() - 1;
                    start = i + 1;
                }
            }
            if (!open.empty())
                return std::nullopt;
            out.push_back(text.substr(start));
            return out;
        }

        // Whether the first character's bracket closes at the last one.
        bool enclosed(std::string_view text)
        {
            if (text.size() < 2 || !((text.front() == '(' && text.back() == ')') || (text.front() == '{' && text.back() == '}')))
                return false;
            int depth = 0;
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                if (std::string_view("({[").contains(text[i]))
                    ++depth;
                else if (std::string_view(")}]").contains(text[i]) && --depth == 0)
                    return i + 1 == text.size();
            }
            return false;
        }

        std::string_view unwrapped(std::string_view text)
        {
            text = trimmed(text);
            while (enclosed(text))
                text = trimmed(text.substr(1, text.size() - 2));
            return text;
        }

        bool add(std::string_view text, Conjunction &out)
        {
            text = unwrapped(text);
            if (text.empty())
                return true;
            const auto either = split(text, "||");
            if (!either || either->size() > 1)
                return false;
            const auto parts = split(text, "&&");
            if (parts->size() > 1)
            {
                for (const std::string_view part : *parts)
                {
                    if (trimmed(part).empty() || !add(part, out))
                        return false;
                }
                return true;
            }
            bool negated = false;
            auto sides = split(text, "==");
            if (sides->size() != 2)
            {
                sides = split(text, "!=");
                negated = true;
            }
            const std::string_view name = trimmed(sides->front());
            if (sides->size() != 2 || name.empty() || name.find_first_of(" \t\n(){}!~&|^") != std::string_view::npos)
            {
                ++out.others;
                return true;
            }
            // A value list may carry Verilog's ' or ` before its brace.
            std::string_view value = trimmed(sides->back());
            if (value.size() > 1 && (value[0] == '\'' || value[0] == '`') && value[1] == '{')
                value.remove_prefix(1);
            value = unwrapped(value);
            Comparison comparison{.name = std::string(name), .negated = negated, .value = {}};
            std::string word;
            for (const char c : value)
            {
                if (c != ',' && !std::isspace(static_cast<unsigned char>(c)))
                    word += c;
                else if (!word.empty())
                    comparison.value.push_back(std::exchange(word, {}));
            }
            if (!word.empty())
                comparison.value.push_back(std::move(word));
            if (comparison.value.empty())
                return false;
            out.comparisons.push_back(std::move(comparison));
            return true;
        }
    }

    std::optional<Conjunction> parse_conjunction(std::string_view text)
    {
        // Deeper than anyone writes: reading it would take long, or too much stack.
        constexpr int deepest = 100;
        int depth = 0;
        for (const char c : text)
        {
            depth += std::string_view("({[").contains(c) ? 1 : std::string_view(")}]").contains(c) ? -1 : 0;
            if (depth > deepest)
                return std::nullopt;
        }
        Conjunction out;
        if (!add(text, out))
            return std::nullopt;
        return out;
    }

    std::string both(const std::string &first, const std::string &second)
    {
        if (first.empty() || second.empty())
            return first.empty() ? second : first;
        const auto wrap = [](const std::string &text) { return text.contains("||") ? "(" + text + ")" : text; };
        return wrap(first) + " && " + wrap(second);
    }
}
