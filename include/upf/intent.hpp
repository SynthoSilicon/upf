#pragma once
// Finding power intent in the database. The classes themselves (le::Upf*) are
// documented in docs/OBJECTS.md; fields that name objects of several classes
// hold full names, which these functions look up. A reference to a design
// object stays when that object is deleted: check that Root still has it.

#include <le/extension.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace upf
{
    /// @brief The session's power intent, if any UPF was read.
    std::optional<le::UpfPowerIntentId> find_intent(const le::Root &root);

    /// @brief A supply: a net, a supply set's function or a port; monostate for none.
    using Supply = std::variant<std::monostate, le::UpfSupplyNetId, le::UpfSupplyFunctionId, le::UpfSupplyPortId>;

    /// @brief The supply with this full name. A port and a net can share a
    /// name: the port is found, as in a power state table.
    Supply find_supply(const le::Root &root, const std::string &full_name);

    /// @brief The function that `function` directly stands for: the one it was
    /// given, or its supply set's stand-in's; nullopt if it has a net, or neither.
    std::optional<le::UpfSupplyFunctionId> next_function(const le::Root &root, le::UpfSupplyFunctionId function);

    /// @brief What a supply set's function really is: the net at the end of
    /// what the function, or its supply set, stands for; the last function
    /// when no net was given.
    Supply resolve_function(const le::Root &root, le::UpfSupplyFunctionId function);

    /// @brief The function `function` (power, ground, ...) of a supply set, or
    /// of the set it stands for; nullopt if neither has it.
    std::optional<le::UpfSupplyFunctionId> find_function(const le::Root &root, le::UpfSupplySetId set, std::string_view function);
}
