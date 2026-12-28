#pragma once
// A session with the design mv (tests/data/verilog), and running UPF commands
// on it as the Tcl layer does: each in a write of its own that a failure
// rolls back.

#include "upf/intent.hpp"
#include "upf/reader.hpp"

#include <le/extension.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace upf::test
{
    const std::filesystem::path data_dir = UPF_TEST_DATA_DIR;

    struct Fixture
    {
        le::Session session;
        Messages messages;

        explicit Fixture(bool with_design = true)
        {
            le::ext::register_all();
            if (!with_design)
                return;
            le::ext::WriteView view = session.write("setup");
            const std::vector<std::string> files{(data_dir / "verilog/cells.v").string(), (data_dir / "verilog/mv.v").string()};
            const auto read = view.read_verilog(files, true, "lib");
            EXPECT_TRUE(read) << read.error();
            (void)view.link_unresolved_instances();
            EXPECT_TRUE(view.set_current_schematic(view.root().get_design_schematic(design(view.root(), "mv"))));
        }

        const le::Root &root() { return session.read().root(); }

        static le::DesignId design(const le::Root &root, const std::string &name)
        {
            return root.get_design_by_name(root.get_library_by_name("lib"), name);
        }

        Result<std::string> run(std::string_view line, const std::string &source = "t.upf:1")
        {
            le::ext::WriteView view = session.write("upf");
            auto done = exec(view, line, source, messages);
            if (!done)
                view.fail();
            return done;
        }

        /// @brief The commands' last result; fails the test at an error.
        std::string ok(std::string_view line)
        {
            auto done = run(line);
            EXPECT_TRUE(done) << line << "\n" << describe(done.error());
            return done.value_or("");
        }
        void ok(std::initializer_list<std::string_view> lines)
        {
            for (const std::string_view line : lines)
                ok(line);
        }

        /// @brief The id of the error a command must fail with.
        std::string error(std::string_view line)
        {
            const auto done = run(line);
            EXPECT_FALSE(done) << line;
            return done ? "" : done.error().id;
        }

        /// @brief How many warnings have this id.
        std::size_t warned(std::string_view id) const
        {
            return static_cast<std::size_t>(std::ranges::count_if(messages.lines(), [&](const std::string &line) { return line.contains(id); }));
        }

        le::UpfPowerIntentId id() { return find_intent(root()).value(); }
        const le::UpfPowerIntentData &intent() { return *root().get_upf_power_intent(id()); }
    };

    /// @brief The names of what a list of occurrences holds: path/name.
    inline std::vector<std::string> names(const le::Root &root, const std::vector<le::OccurrenceOf<le::InstanceId>> &cells)
    {
        std::vector<std::string> out;
        for (const auto &cell : cells)
        {
            std::string name;
            for (const le::InstanceId above : cell.occurrence.path)
                name += root.get_instance(above)->name + "/";
            out.push_back(name + root.get_instance(cell.id)->name);
        }
        return out;
    }

    using Names = std::vector<std::string>;
}
