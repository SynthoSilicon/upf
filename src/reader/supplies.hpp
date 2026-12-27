#pragma once
// What the supply set commands share with the domain commands.

#include "reader/context.hpp"

namespace upf::reader
{
    /// @brief A domain's own supply set, made if it isn't there.
    Result<le::UpfSupplySetId> domain_supply_set(Context &ctx, le::UpfPowerDomainId domain, const std::string &handle);
    /// @brief Makes `own` stand for `other`; UPF-013 if it already stands for another, or a loop would close.
    Result<void> associate(Context &ctx, le::UpfSupplySetId own, le::UpfSupplySetId other);
    /// @brief Gives a supply set's function its supply: a net's or another function's name in the command.
    Result<void> set_function(Context &ctx, le::UpfSupplySetId set, const std::string &function, const std::string &supply);
}
