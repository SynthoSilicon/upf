#pragma once
// Running UPF commands without Tcl: each is a list of words, already
// substituted. The Tcl layer runs a file in an interpreter whose UPF commands
// call exec().

#include "upf/util/error.hpp"

#include <le/extension.hpp>

#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace upf
{
    /// @brief The warnings of one read, in order.
    class Messages
    {
    public:
        void warn(std::string_view id, std::string_view source, std::string_view text);
        /// @brief warn(), but only the first time for `key`.
        void warn_once(const std::string &key, std::string_view id, std::string_view source, std::string_view text);
        /// @brief `file:line: Warning: [UPF-006] text`, one per warning.
        const std::vector<std::string> &lines() const { return lines_; }
        /// @brief The lines so far, which are forgotten; what was warned of once stays so.
        std::vector<std::string> take_lines() { return std::exchange(lines_, {}); }

    private:
        std::vector<std::string> lines_;
        std::set<std::string> seen_;
    };

    /// @brief The power intent, made on first use for the current Layout's
    /// Design, else the current Schematic's. UPF-001 when there is no design,
    /// or the intent is another design's.
    Result<le::UpfPowerIntentId> ensure_intent(le::ext::WriteView &view);

    /// @brief Runs one command and returns its Tcl result. `source` is its
    /// file:line. A command of the standard that isn't modelled is kept
    /// as a UpfCommand with a warning; one that isn't UPF's is UPF-006. After an error the caller fails the view.
    Result<std::string> exec(le::ext::WriteView &view, std::span<const std::string> words, const std::string &source, Messages &messages);
    /// @brief exec() of a command line, split as a Tcl list.
    Result<std::string> exec(le::ext::WriteView &view, std::string_view line, const std::string &source, Messages &messages);

    /// @brief Every UPF command name, sorted.
    std::vector<std::string> command_names();

    /// @brief What a load changes and puts back: the scope commands run in, and the one / means.
    struct Scopes
    {
        std::string current;
        std::string root;
    };
    Result<Scopes> scopes(le::ext::WriteView &view);
    Result<void> set_scopes(le::ext::WriteView &view, const Scopes &scopes);
    /// @brief `name`, from the current scope, as a path from the top design; UPF-010 if it isn't an instance with a netlist.
    Result<std::string> find_scope(le::ext::WriteView &view, const std::string &name);
    /// @brief Ends a file: notes that it was read, and closes a power model it left open (UPF-019).
    Result<void> finish_file(le::ext::WriteView &view, const std::string &file, Messages &messages);
}
