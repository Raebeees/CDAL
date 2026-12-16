# BSX: plugin loader on top of the CDAL runtime. Included from the top-level CMakeLists.txt.
option(CDAL_BUILD_BSX_FOCUS_RECOVERY "Build experimental FocusLoadTrace for manual save recovery testing" OFF)

add_library(bsx_headers INTERFACE)
add_library(bsx::headers ALIAS bsx_headers)
target_include_directories(bsx_headers INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)

# The part of BSX.asi that doesn't need the game, shared by BSX.asi and the tests.
find_package(Threads REQUIRED)
add_library(bsx_loader STATIC src/loader.cpp src/locale.cpp src/thunk.cpp src/callback_guard.cpp src/buffered_log.cpp src/event_sanity.cpp
    src/game_events.cpp src/after_events.cpp src/combat_events.cpp src/key_observer.cpp src/gamepad.cpp)
if(WIN32)
    target_sources(bsx_loader PRIVATE src/window_input.cpp)
    target_link_libraries(bsx_loader PUBLIC comctl32)
endif()
target_link_libraries(bsx_loader PUBLIC bsx_headers cdal_runtime ${CMAKE_DL_LIBS} Threads::Threads)
target_compile_features(bsx_loader PUBLIC cxx_std_17)
target_compile_options(bsx_loader PRIVATE ${CDAL_WARNINGS})
set_target_properties(bsx_loader PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(WIN32)
    target_sources(bsx_loader PRIVATE src/cosave.cpp src/cosave_io.cpp)
    target_link_libraries(bsx_loader PRIVATE bcrypt)
endif()

if(WIN32 AND CDAL_BUILD_TOOLS)
    add_library(bsx_asi SHARED src/bsx_asi.cpp src/completion.cpp src/cosave_native.cpp)
    target_link_libraries(bsx_asi PRIVATE bsx_loader)
    if(MSVC)
        target_link_libraries(bsx_asi PRIVATE delayimp)
        target_link_options(bsx_asi PRIVATE "/DELAYLOAD:cdal.dll")
    endif()
    target_compile_options(bsx_asi PRIVATE ${CDAL_WARNINGS})
    set_target_properties(bsx_asi PROPERTIES OUTPUT_NAME BSX PREFIX "" SUFFIX ".asi")
    file(STRINGS src/loader.hpp bsx_version REGEX "#define BSX_VERSION_STRING ")
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" bsx_version "${bsx_version}")
    cdal_version_resource(bsx_asi "BSX: plugin loader on CDAL for Crimson Desert" BSX ${bsx_version})

    if(CDAL_BUILD_BSX_FOCUS_RECOVERY)
        add_subdirectory(focus_recovery)
    endif()

    add_library(hello_bsx MODULE examples/hello_bsx.c)
    target_link_libraries(hello_bsx PRIVATE bsx_headers cdal_runtime)
    set_target_properties(hello_bsx PROPERTIES PREFIX "")
    # The sample third-party plugin; examples/fight_tally/CMakeLists.txt builds it from the SDK instead.
    add_library(fight_tally MODULE examples/fight_tally/fight_tally.c)
    target_link_libraries(fight_tally PRIVATE bsx_headers cdal_runtime)
    target_compile_options(fight_tally PRIVATE ${CDAL_WARNINGS})
    set_target_properties(fight_tally PROPERTIES PREFIX "")
    add_library(world_hud MODULE examples/world_hud/world_hud.cpp)
    target_link_libraries(world_hud PRIVATE bsx_headers)
    target_compile_features(world_hud PRIVATE cxx_std_17)
    target_compile_options(world_hud PRIVATE ${CDAL_WARNINGS})
    set_target_properties(world_hud PROPERTIES PREFIX "")
    # Same diagnostic in both phases; distinct names and logs allow side-by-side tracing.
    foreach(variant IN ITEMS bsx_selftest bsx_selftest_early)
        add_library(${variant} MODULE examples/bsx_selftest/bsx_selftest.c)
        target_link_libraries(${variant} PRIVATE bsx_headers cdal_runtime)
        target_compile_options(${variant} PRIVATE ${CDAL_WARNINGS})
        set_target_properties(${variant} PROPERTIES PREFIX "")
        if(MINGW)
            target_link_options(${variant} PRIVATE -static)
        endif()
    endforeach()
    target_compile_definitions(bsx_selftest_early PRIVATE BSX_SELFTEST_EARLY=1)
    if(CDAL_BUILD_TESTS)
        foreach(phase IN ITEMS normal early)
            add_executable(bsx_selftest_test_${phase} examples/bsx_selftest/test_selftest.c)
            target_link_libraries(bsx_selftest_test_${phase} PRIVATE bsx_headers cdal_runtime)
            target_compile_options(bsx_selftest_test_${phase} PRIVATE ${CDAL_WARNINGS})
            add_test(NAME bsx_selftest_${phase} COMMAND bsx_selftest_test_${phase}
                ${CMAKE_CURRENT_BINARY_DIR}/selftest-${phase})
            set_tests_properties(bsx_selftest_${phase} PROPERTIES ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
        endforeach()
        target_compile_definitions(bsx_selftest_test_early PRIVATE BSX_SELFTEST_EARLY=1)
        if(CDAL_BUILD_HOOKS AND MSVC)
            add_executable(bsx_selftest_sleep_test examples/bsx_selftest/test_sleep_trace.c)
            target_link_libraries(bsx_selftest_sleep_test PRIVATE bsx_headers cdal_runtime)
            target_compile_options(bsx_selftest_sleep_test PRIVATE ${CDAL_WARNINGS})
            add_test(NAME bsx_selftest_sleep COMMAND bsx_selftest_sleep_test
                ${CMAKE_CURRENT_BINARY_DIR}/selftest-sleep)
            add_test(NAME bsx_selftest_sleep_3462 COMMAND bsx_selftest_sleep_test
                ${CMAKE_CURRENT_BINARY_DIR}/selftest-sleep-3462 1.0.0.3462)
            add_test(NAME bsx_selftest_sleep_future COMMAND bsx_selftest_sleep_test
                ${CMAKE_CURRENT_BINARY_DIR}/selftest-sleep-future future-data)
            set_tests_properties(bsx_selftest_sleep bsx_selftest_sleep_3462 bsx_selftest_sleep_future PROPERTIES TIMEOUT 60 ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
            add_executable(bsx_selftest_request_test examples/bsx_selftest/test_request_trace.c)
            target_link_libraries(bsx_selftest_request_test PRIVATE bsx_headers cdal_runtime)
            target_compile_options(bsx_selftest_request_test PRIVATE ${CDAL_WARNINGS})
            add_test(NAME bsx_selftest_requests COMMAND bsx_selftest_request_test
                ${CMAKE_CURRENT_BINARY_DIR}/selftest-requests)
            set_tests_properties(bsx_selftest_requests PROPERTIES TIMEOUT 60 ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
        endif()
    endif()
    if(MINGW)
        target_link_options(bsx_asi PRIVATE -static)
        target_link_options(hello_bsx PRIVATE -static)
        target_link_options(fight_tally PRIVATE -static)
    endif()
endif()

if(CDAL_BUILD_TESTS)
    # Fight Tally's source with a fake BSX; needs only the headers, so it runs on every platform.
    add_executable(fight_tally_test examples/fight_tally/test_fight_tally.c)
    target_link_libraries(fight_tally_test PRIVATE bsx_headers cdal)
    target_compile_options(fight_tally_test PRIVATE ${CDAL_WARNINGS})
    add_test(NAME bsx_fight_tally COMMAND fight_tally_test)
    add_executable(world_hud_test examples/world_hud/test_world_hud.cpp)
    target_link_libraries(world_hud_test PRIVATE bsx_headers)
    target_compile_features(world_hud_test PRIVATE cxx_std_17)
    target_compile_options(world_hud_test PRIVATE ${CDAL_WARNINGS})
    add_test(NAME bsx_world_hud COMMAND world_hud_test)
    if(WIN32)
        add_executable(bsx_cosave_tests tests/test_cosave.cpp)
        target_link_libraries(bsx_cosave_tests PRIVATE bsx_loader)
        target_compile_options(bsx_cosave_tests PRIVATE ${CDAL_WARNINGS})
        add_test(NAME bsx_cosave COMMAND bsx_cosave_tests ${CMAKE_CURRENT_BINARY_DIR}/cosave-scratch)
        set_tests_properties(bsx_cosave PROPERTIES TIMEOUT 60 ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
    endif()
    if(CDAL_BUILD_HOOKS)
        add_executable(bsx_combat_events_tests tests/test_combat_events.cpp)
        target_link_libraries(bsx_combat_events_tests PRIVATE bsx_loader)
        target_compile_options(bsx_combat_events_tests PRIVATE ${CDAL_WARNINGS})
        add_test(NAME bsx_combat_events COMMAND bsx_combat_events_tests ${CMAKE_CURRENT_BINARY_DIR}/combat-scratch)
        set_tests_properties(bsx_combat_events PROPERTIES TIMEOUT 60)
        if(WIN32)
            set_tests_properties(bsx_combat_events PROPERTIES ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
        endif()
        add_executable(bsx_after_events_tests tests/test_after_events.cpp)
        target_link_libraries(bsx_after_events_tests PRIVATE bsx_loader)
        target_compile_options(bsx_after_events_tests PRIVATE ${CDAL_WARNINGS})
        add_test(NAME bsx_after_events COMMAND bsx_after_events_tests ${CMAKE_CURRENT_BINARY_DIR}/after-scratch)
        set_tests_properties(bsx_after_events PROPERTIES TIMEOUT 60)
        if(WIN32)
            set_tests_properties(bsx_after_events PROPERTIES ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
        endif()
    endif()
    # One test plugin per case of tests/plugins/test_plugin.c, named so that file order differs
    # from load order.
    set(BSX_TEST_PLUGIN_DIR ${CMAKE_CURRENT_BINARY_DIR}/test-plugins)
    set(BSX_TEST_PLUGINS
        a_core 1  0_ui 2  b_late 3  c_needs_missing 4  d_needs_absent 5  e_needs_off 6
        f_cycle_a 7  f_cycle_b 8  g_future 9  h_duplicate 10  i_fails 11  j_not_plugin 12
        k_opt_out 13  l_old 14  m_early 15  n_early_needs_core 16  q_future_ok 17  r_needs_future 18
        s_early_x 19  t_normal_y 20)
    set(bsx_test_plugin_targets)
    while(BSX_TEST_PLUGINS)
        list(POP_FRONT BSX_TEST_PLUGINS name case)
        add_library(bsx_tp_${name} MODULE tests/plugins/test_plugin.c)
        target_link_libraries(bsx_tp_${name} PRIVATE bsx_headers cdal_runtime)
        target_compile_definitions(bsx_tp_${name} PRIVATE TP_CASE=${case})
        # $<0:> keeps multi-config generators from adding a Release/ or Debug/ folder.
        set_target_properties(bsx_tp_${name} PROPERTIES OUTPUT_NAME ${name} PREFIX ""
            LIBRARY_OUTPUT_DIRECTORY ${BSX_TEST_PLUGIN_DIR}$<0:>
            C_VISIBILITY_PRESET hidden)
        list(APPEND bsx_test_plugin_targets bsx_tp_${name})
    endwhile()
    set(BSX_THROWING_PLUGINS u_throws 1  v_load_throws 2  w_query_throws 3)
    while(BSX_THROWING_PLUGINS)
        list(POP_FRONT BSX_THROWING_PLUGINS name case)
        add_library(bsx_tp_${name} MODULE tests/plugins/test_plugin_throw.cpp)
        target_link_libraries(bsx_tp_${name} PRIVATE bsx_headers)
        target_compile_definitions(bsx_tp_${name} PRIVATE TP_CASE=${case})
        set_target_properties(bsx_tp_${name} PROPERTIES OUTPUT_NAME ${name} PREFIX ""
            LIBRARY_OUTPUT_DIRECTORY ${BSX_TEST_PLUGIN_DIR}$<0:>
            CXX_VISIBILITY_PRESET hidden)
        list(APPEND bsx_test_plugin_targets bsx_tp_${name})
    endwhile()

    add_executable(bsx_tests tests/test_loader.cpp)
    target_link_libraries(bsx_tests PRIVATE bsx_loader)
    target_compile_options(bsx_tests PRIVATE ${CDAL_WARNINGS})
    add_dependencies(bsx_tests cdal_fixture ${bsx_test_plugin_targets})
    add_test(NAME bsx COMMAND bsx_tests ${CDAL_FIXTURE_DIR} ${BSX_TEST_PLUGIN_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}/test-scratch)
    if(WIN32)
        set_tests_properties(bsx PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
    endif()

    add_executable(bsx_completion_tests tests/test_completion.cpp)
    target_link_libraries(bsx_completion_tests PRIVATE bsx_headers cdal)
    target_compile_features(bsx_completion_tests PRIVATE cxx_std_17)
    target_compile_options(bsx_completion_tests PRIVATE ${CDAL_WARNINGS})
    add_test(NAME bsx_completion COMMAND bsx_completion_tests)

    # Separate fixtures keep the existing load-order test's plugin inventory unchanged.
    set(BSX_HELPER_PLUGIN_DIR ${CMAKE_CURRENT_BINARY_DIR}/helper-plugins)
    set(BSX_HELPER_PLUGINS a_helpers 1 b_future_headers 2 c_new_api 3 d_fails_helpers 4
                          e_short_info 5 f_needs_future 6)
    set(bsx_helper_targets)
    while(BSX_HELPER_PLUGINS)
        list(POP_FRONT BSX_HELPER_PLUGINS name case)
        add_library(bsx_hp_${name} MODULE tests/plugins/test_plugin_helpers.c)
        target_link_libraries(bsx_hp_${name} PRIVATE bsx_headers)
        target_compile_definitions(bsx_hp_${name} PRIVATE TP_CASE=${case})
        set_target_properties(bsx_hp_${name} PROPERTIES OUTPUT_NAME ${name} PREFIX ""
            LIBRARY_OUTPUT_DIRECTORY ${BSX_HELPER_PLUGIN_DIR}$<0:> C_VISIBILITY_PRESET hidden)
        list(APPEND bsx_helper_targets bsx_hp_${name})
    endwhile()
    add_library(bsx_hp_api1 MODULE tests/plugins/test_plugin_api1.c)
    set_target_properties(bsx_hp_api1 PROPERTIES OUTPUT_NAME g_api1 PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY ${BSX_HELPER_PLUGIN_DIR}$<0:> C_VISIBILITY_PRESET hidden)
    find_package(Threads REQUIRED)
    add_executable(bsx_helpers_tests tests/test_helpers.cpp)
    target_link_libraries(bsx_helpers_tests PRIVATE bsx_loader Threads::Threads)
    target_compile_options(bsx_helpers_tests PRIVATE ${CDAL_WARNINGS})
    add_dependencies(bsx_helpers_tests ${bsx_helper_targets} bsx_hp_api1)
    add_test(NAME bsx_helpers COMMAND bsx_helpers_tests ${BSX_HELPER_PLUGIN_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}/helper-scratch)
    set_tests_properties(bsx_helpers PROPERTIES TIMEOUT 60)
    if(WIN32)
        set_tests_properties(bsx_helpers PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
    endif()

    set(BSX_SAFETY_PLUGIN_DIR ${CMAKE_CURRENT_BINARY_DIR}/safety-plugins)
    set(BSX_SAFETY_PLUGINS a_faulty 1 b_healthy 2 c_interrupted 3)
    set(bsx_safety_targets)
    while(BSX_SAFETY_PLUGINS)
        list(POP_FRONT BSX_SAFETY_PLUGINS name case)
        add_library(bsx_sp_${name} MODULE tests/plugins/test_plugin_safety.cpp)
        target_link_libraries(bsx_sp_${name} PRIVATE bsx_headers)
        target_compile_definitions(bsx_sp_${name} PRIVATE TP_CASE=${case})
        set_target_properties(bsx_sp_${name} PROPERTIES OUTPUT_NAME ${name} PREFIX ""
            LIBRARY_OUTPUT_DIRECTORY ${BSX_SAFETY_PLUGIN_DIR}$<0:> CXX_VISIBILITY_PRESET hidden)
        list(APPEND bsx_safety_targets bsx_sp_${name})
    endwhile()
    add_executable(bsx_safety_tests tests/test_safety.cpp)
    target_link_libraries(bsx_safety_tests PRIVATE bsx_loader)
    target_compile_options(bsx_safety_tests PRIVATE ${CDAL_WARNINGS})
    add_dependencies(bsx_safety_tests ${bsx_safety_targets})
    add_test(NAME bsx_safety COMMAND bsx_safety_tests ${BSX_SAFETY_PLUGIN_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}/safety-scratch)
    set_tests_properties(bsx_safety PROPERTIES TIMEOUT 60)
    if(WIN32)
        set_tests_properties(bsx_safety PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
    endif()

    foreach(test dispatch log sanity events replay stat_change world_ready keys settings locale)
        add_executable(bsx_${test}_tests tests/test_${test}.cpp)
        target_link_libraries(bsx_${test}_tests PRIVATE bsx_loader)
        target_compile_options(bsx_${test}_tests PRIVATE ${CDAL_WARNINGS})
        add_test(NAME bsx_${test} COMMAND bsx_${test}_tests ${CMAKE_CURRENT_BINARY_DIR}/${test}-scratch)
        set_tests_properties(bsx_${test} PROPERTIES TIMEOUT 60)
        if(WIN32)
            set_tests_properties(bsx_${test} PROPERTIES ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
        endif()
    endforeach()
    if(WIN32)
        target_sources(bsx_world_ready_tests PRIVATE src/completion.cpp)
        if(MSVC)
            add_library(bsx_old_cdal_stub MODULE tests/plugins/old_cdal_stub.c)
            set_target_properties(bsx_old_cdal_stub PROPERTIES OUTPUT_NAME old_cdal_stub PREFIX ""
                LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/preflight-stub$<0:>)
            add_executable(bsx_cdal_preflight_tests tests/test_cdal_preflight.cpp)
            target_compile_features(bsx_cdal_preflight_tests PRIVATE cxx_std_17)
            target_compile_options(bsx_cdal_preflight_tests PRIVATE ${CDAL_WARNINGS})
            add_dependencies(bsx_cdal_preflight_tests bsx_asi bsx_old_cdal_stub cdal_runtime)
            add_test(NAME bsx_cdal_preflight COMMAND bsx_cdal_preflight_tests
                ${CMAKE_CURRENT_BINARY_DIR}/preflight-scratch
                $<TARGET_FILE:bsx_asi>
                $<TARGET_FILE:bsx_old_cdal_stub>
                $<TARGET_FILE:cdal_runtime>)
            set_tests_properties(bsx_cdal_preflight PROPERTIES TIMEOUT 30)
        endif()
    endif()
endif()
