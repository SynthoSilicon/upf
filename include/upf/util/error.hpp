#pragma once
// The extension's error value: returned in std::expected, never thrown.

#include <expected>
#include <string>
#include <utility>

namespace upf
{
    struct Error
    {
        /// @brief The message id (`UPF-012`), listed in docs/MESSAGES.md.
        std::string id;
        std::string text;
    };

    template <class T>
    using Result = std::expected<T, Error>;

    /// @brief `return fail("UPF-001", "...")` from a function returning Result<T>.
    inline std::unexpected<Error> fail(std::string id, std::string text)
    {
        return std::unexpected(Error{std::move(id), std::move(text)});
    }

    /// @brief `[UPF-012] text`.
    inline std::string describe(const Error &error) { return "[" + error.id + "] " + error.text; }
}
