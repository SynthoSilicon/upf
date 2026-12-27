#include "upf/intent.hpp"

namespace upf
{
    std::optional<le::UpfPowerIntentId> find_intent(const le::Root &root)
    {
        const le::UpfPowerIntentId id = root.get_upf_power_intent_by_name("upf");
        return id.valid() ? std::optional(id) : std::nullopt;
    }

    Supply find_supply(const le::Root &root, const std::string &full_name)
    {
        if (const auto port = root.get_upf_supply_port_by_name(full_name); port.valid())
            return port;
        if (const auto net = root.get_upf_supply_net_by_name(full_name); net.valid())
            return net;
        if (const auto function = root.get_upf_supply_function_by_name(full_name); function.valid())
            return function;
        return std::monostate{};
    }

    std::optional<le::UpfSupplyFunctionId> find_function(const le::Root &root, le::UpfSupplySetId set, std::string_view function)
    {
        // A set that stands for another has its functions; reading refuses loops.
        while (const le::UpfSupplySetData *data = root.get_upf_supply_set(set))
        {
            for (const le::UpfSupplyFunctionId id : root.get_upf_supply_set_functions(set))
                if (root.get_upf_supply_function(id)->function == function)
                    return id;
            set = data->same_as;
        }
        return std::nullopt;
    }

    std::optional<le::UpfSupplyFunctionId> next_function(const le::Root &root, le::UpfSupplyFunctionId function)
    {
        const le::UpfSupplyFunctionData *data = root.get_upf_supply_function(function);
        if (!data || root.get_upf_supply_net(data->net))
            return std::nullopt;
        if (root.get_upf_supply_function(data->same_as))
            return data->same_as;
        const le::UpfSupplySetData *set = root.get_upf_supply_set(data->supply_set);
        return set ? find_function(root, set->same_as, data->function) : std::nullopt;
    }

    Supply resolve_function(const le::Root &root, le::UpfSupplyFunctionId function)
    {
        while (const auto next = next_function(root, function))
            function = *next;
        const le::UpfSupplyFunctionData *data = root.get_upf_supply_function(function);
        if (!data)
            return std::monostate{};
        return root.get_upf_supply_net(data->net) ? Supply(data->net) : Supply(function);
    }
}
