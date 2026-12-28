#pragma once
// Where a UPF command runs: its write view, the power intent, the scope, and
// the names it can use. Names in a command are relative to the current scope,
// or with a leading / to the root scope; stored names are full names, paths
// from the top design.

#include "reader/args.hpp"
#include "upf/reader.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace upf::reader
{
    template <class T>
    using Occ = le::OccurrenceOf<T>;

    /// @brief One level of the design: the top, or an instance.
    struct Level
    {
        /// @brief Invalid for a cell without a netlist.
        le::SchematicId schematic;
        /// @brief Invalid for the top.
        le::InstanceId instance;
        /// @brief Where the instance is.
        le::Occurrence outside;
        /// @brief Where its contents are.
        le::Occurrence inside;
    };

    /// @brief Design objects a command names, by kind, and all their full names.
    struct Elements
    {
        std::vector<std::string> names;
        std::vector<Occ<le::InstanceId>> cells;
        std::vector<Occ<le::PinId>> pins;
        std::vector<Occ<le::PortId>> ports;
        /// @brief One of them is the top design.
        bool top = false;
    };

    /// @brief A logic signal: at most one of the three is set (none for a UPF logic net or port).
    struct Signal
    {
        std::string name;
        Occ<le::NetId> net;
        Occ<le::PinId> pin;
        Occ<le::PortId> port;
    };

    struct SupplyRef
    {
        std::string name;
        le::UpfSupplyNetId net;
        le::UpfSupplyFunctionId function;
        le::UpfSupplyPortId port;
    };

    class Context
    {
    public:
        Context(le::ext::WriteView &view, le::UpfPowerIntentId intent, std::string source, Messages &messages)
            : view_(view), intent_(intent), source_(std::move(source)), messages_(messages)
        {
        }

        le::ext::WriteView &view() { return view_; }
        const le::Root &root() const { return view_.root(); }
        le::UpfPowerIntentId intent() const { return intent_; }
        const le::UpfPowerIntentData &data() const { return *root().get_upf_power_intent(intent_); }
        const std::string &source() const { return source_; }
        Messages &messages() { return messages_; }
        void warn(std::string_view id, std::string_view text) { messages_.warn(id, source_, text); }

        /// @brief Fills in where `data`'s command is.
        template <class Data>
        Result<void> stamp(Data &data)
        {
            const auto number = sequence();
            if (!number)
                return std::unexpected(number.error());
            data.source = source_;
            data.sequence = *number;
            data.scope = this->data().current_scope;
            return {};
        }

        /// @brief The source of an object from `made_at` that this command changes: every command's, in order.
        std::string changed_at(const std::string &made_at) const
        {
            if (source_.empty() || made_at == source_ || made_at.ends_with(", " + source_))
                return made_at;
            return made_at.empty() ? source_ : made_at + ", " + source_;
        }

        // Names.
        /// @brief `name` as a full name.
        std::string full(std::string_view name) const;
        /// @brief full() for an object to be made: the scope it's in must exist.
        Result<std::string> new_name(const std::string &name) const;
        /// @brief A full name relative to the current scope, if it's in it; else from the root scope.
        std::string relative(const std::string &full) const;

        // The design.
        /// @brief The instance (or the top) with this full name.
        std::optional<Level> level(const std::string &full) const;
        /// @brief The instances, instance pins and ports `names` say; UPF-010
        /// for one that isn't there. A bus means its bits.
        Result<Elements> elements(const std::vector<std::string> &names) const;
        /// @brief elements() that must all be instances.
        Result<std::vector<Occ<le::InstanceId>>> cells(const std::vector<std::string> &names) const;
        Result<Signal> signal(const std::string &name) const;
        /// @brief Tries every way to read a full name as a path to an object:
        /// a name in the design can itself hold a / (or a . for a generate
        /// block). `found` gets the level and the rest of the name, the
        /// longest path first, until it returns true.
        bool walk(const std::string &full, const std::function<bool(const Level &, const std::string &)> &found) const;

        // Power intent objects, by name in the command: UPF-011 when there is none.
        Result<le::UpfPowerDomainId> domain(const std::string &name) const;
        /// @brief A supply set; a domain's own primary, default_isolation or default_retention is made when first named.
        Result<le::UpfSupplySetId> supply_set(const std::string &name);
        Result<le::UpfSupplySetId> supply_set_at(const std::string &full);
        /// @brief A supply net, a supply set's function or a supply port; a net before a port unless `port_first`.
        Result<SupplyRef> supply(const std::string &name, bool port_first = false);
        std::optional<SupplyRef> supply_at(const std::string &full, bool port_first = false);
        /// @brief The full name of a supply set or a domain.
        Result<std::string> supply_of(const std::string &name);
        /// @brief A supply set's function, made if it isn't there.
        Result<le::UpfSupplyFunctionId> function(le::UpfSupplySetId set, const std::string &function);

    private:
        Result<int> sequence();
        bool walk(const Level &level, const std::vector<std::string> &parts, std::size_t first,
                  const std::function<bool(const Level &, const std::string &)> &found) const;
        bool add_element(const std::string &full, Elements &out) const;

        le::ext::WriteView &view_;
        le::UpfPowerIntentId intent_;
        std::string source_;
        Messages &messages_;
        std::optional<int> sequence_;
    };

    using Handler = std::function<Result<std::string>(Context &, const Args &)>;
    using RawHandler = std::function<Result<std::string>(Context &, std::span<const std::string>)>;

    struct Command
    {
        Spec spec;
        Handler run;
        RawHandler run_raw;
    };
    using Commands = std::map<std::string, Command, std::less<>>;

    /// @brief `name`, from the current scope, as set_scope takes it: the full name of an instance with a netlist.
    Result<std::string> scope_for(Context &ctx, const std::string &name);

    void add_scope_commands(Commands &commands);
    void add_domain_commands(Commands &commands);
    void add_supply_commands(Commands &commands);
    void add_state_commands(Commands &commands);
    void add_strategy_commands(Commands &commands);
    void add_other_commands(Commands &commands);

    /// @brief An id from a generated edit, or its message as UPF-018.
    template <class T>
    Result<T> edited(std::expected<T, std::string> result)
    {
        if (!result)
            return fail("UPF-018", std::move(result.error()));
        if constexpr (!std::is_void_v<T>)
            return std::move(*result);
        else
            return {};
    }

    /// @brief The error for a name that's taken.
    std::unexpected<Error> exists(std::string_view what, const std::string &name);
}

/// @brief Returns the error of a Result from the calling function.
#define UPF_TRY(result)                              \
    do                                               \
    {                                                \
        if (auto &&r_ = (result); !r_)               \
            return std::unexpected(std::move(r_.error())); \
    } while (false)
