// SWIG-facing C functions: running one UPF command, and the scopes a file is
// read in. Built into the le_tcl module only.

#include "upf/reader.hpp"
#include "upf/util/tcl_list.hpp"

#include <le/extension_tcl.hpp>

#include <format>
#include <string>
#include <utility>

namespace
{
    // What a session's commands keep between calls (never in statics,
    // AGENTS.md "State"). A returned const char * points into it.
    struct State
    {
        std::string result;
        std::string last_error;
        std::string text;
        upf::Messages messages;
    };

    le::ext::ExtensionContext context() { return le::ext::ExtensionContext(le::ext::tcl_session(), "upf"); }

    int failed(State &state, std::string text)
    {
        state.last_error = std::move(text);
        return 1;
    }

    // Runs `body(view)` in a write of its own, whose edits are dropped if it
    // fails; its text is the command's result.
    template <class Body>
    int run(const std::string &label, const Body &body)
    {
        le::ext::ExtensionContext ctx = context();
        State &state = ctx.data<State>();
        le::ext::WriteView view = ctx.write(label);
        upf::Result<std::string> done = body(view, state);
        if (!done)
        {
            view.fail();
            return failed(state, upf::describe(done.error()));
        }
        state.result = *std::move(done);
        return 0;
    }

    upf::Result<std::string> nothing(upf::Result<void> done)
    {
        if (!done)
            return std::unexpected(std::move(done.error()));
        return std::string();
    }
}

const char *upf_command_names_cmd()
{
    le::ext::ExtensionContext ctx = context();
    State &state = ctx.data<State>();
    state.text = upf::util::join_tcl_list(upf::command_names());
    return state.text.c_str();
}

int upf_begin_cmd()
{
    return run("upf",
               [](le::ext::WriteView &view, State &state)
               {
                   state.messages = {};
                   const auto intent = upf::ensure_intent(view);
                   return nothing(intent ? upf::Result<void>() : std::unexpected(intent.error()));
               });
}

int upf_exec_cmd(const char *source, int continue_on_error, const char *cmdline)
{
    const int status = run(cmdline, [&](le::ext::WriteView &view, State &state) { return upf::exec(view, std::string_view(cmdline), source, state.messages); });
    if (status == 0 || !continue_on_error)
        return status;
    le::ext::ExtensionContext ctx = context();
    State &state = ctx.data<State>();
    state.messages.warn("UPF-017", source, std::format("skipped: {}", state.last_error));
    state.result.clear();
    return 0;
}

int upf_scopes_cmd()
{
    return run("upf scope",
               [](le::ext::WriteView &view, State &) -> upf::Result<std::string>
               {
                   const auto scopes = upf::scopes(view);
                   if (!scopes)
                       return std::unexpected(scopes.error());
                   return upf::util::join_tcl_list(std::vector<std::string>{scopes->current, scopes->root});
               });
}

int upf_set_scopes_cmd(const char *current, const char *root)
{
    return run("upf scope", [&](le::ext::WriteView &view, State &) { return nothing(upf::set_scopes(view, {.current = current, .root = root})); });
}

int upf_find_scope_cmd(const char *name)
{
    return run("upf scope", [&](le::ext::WriteView &view, State &) { return upf::find_scope(view, name); });
}

int upf_finish_file_cmd(const char *file)
{
    return run("upf file", [&](le::ext::WriteView &view, State &state) { return nothing(upf::finish_file(view, file, state.messages)); });
}

const char *upf_last_error_cmd()
{
    le::ext::ExtensionContext ctx = context();
    return ctx.data<State>().last_error.c_str();
}

const char *upf_last_result_cmd()
{
    le::ext::ExtensionContext ctx = context();
    return ctx.data<State>().result.c_str();
}

const char *upf_take_messages_cmd()
{
    le::ext::ExtensionContext ctx = context();
    State &state = ctx.data<State>();
    state.text.clear();
    for (const std::string &line : state.messages.take_lines())
        state.text += line + "\n";
    return state.text.c_str();
}
