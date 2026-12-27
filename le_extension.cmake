# Sources are listed explicitly (no globbing).
le_add_extension(upf
    # The core: no Tcl or GUI dependency. include/upf/ is the public C++ API
    # that dependents use (#include "upf/intent.hpp").
    CORE_SOURCES
        src/intent.cpp
        src/reader/args.cpp
        src/reader/commands.cpp
        src/reader/context.cpp
        src/reader/domains.cpp
        src/reader/expression.cpp
        src/reader/other.cpp
        src/reader/scope.cpp
        src/reader/states.cpp
        src/reader/strategies.cpp
        src/reader/supplies.cpp
        src/upf.cpp
        src/util/match.cpp
        src/util/tcl_list.cpp
    CORE_INCLUDE  include src
    TESTS
        tests/unit/args_test.cpp
        tests/unit/damaged_test.cpp
        tests/unit/domains_test.cpp
        tests/unit/expression_test.cpp
        tests/unit/led_test.cpp
        tests/unit/match_test.cpp
        tests/unit/scope_test.cpp
        tests/unit/states_test.cpp
        tests/unit/strategies_test.cpp
        tests/unit/supplies_test.cpp
        tests/unit/tcl_list_test.cpp
    # Tcl commands: SWIG declarations and their C functions (le_tcl only).
    TCL_SWIG      tcl/upf.i
    TCL_SOURCES   tcl/upf_tcl.cpp
)

# C++ tests find their data files here (tests/data/...).
if(TARGET upf_tests)
    target_compile_definitions(upf_tests PRIVATE UPF_TEST_DATA_DIR="${CMAKE_CURRENT_LIST_DIR}/tests/data")
endif()

# Warning-free under -Wall -Wextra. Layout Engine's headers are included as
# system headers, so their warnings don't drown ours.
get_target_property(upf_le_includes le::extension_sdk INTERFACE_INCLUDE_DIRECTORIES)
foreach(target upf_core upf_tests upf_tcl)
    if(TARGET ${target})
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
        if(upf_le_includes)
            target_include_directories(${target} SYSTEM PRIVATE ${upf_le_includes})
        endif()
    endif()
endforeach()
