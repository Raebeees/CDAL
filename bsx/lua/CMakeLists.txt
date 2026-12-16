if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   NOT CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "BSX Lua currently requires Windows x64 and MSVC.")
endif()
if(NOT CDAL_BUILD_RUNTIME)
    message(FATAL_ERROR "BSX.Lua.dll requires CDAL_BUILD_RUNTIME=ON.")
endif()
# LuaJIT on Win64 unwinds Lua errors via RtlUnwindEx (STATUS_LONGJUMP) through
# extern "C" frames such as luaL_error; /EHs preserves EH4 state tracking across them.
string(REPLACE "/EHsc" "/EHs" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

# Upstream v2.1 at 2026-10-29: GC64 custom allocators and documented asynchronous
# CHECKHOOK interruption. Pin the full revision; never follow the moving branch.
set(BSX_LUAJIT_COMMIT 8ca762976ebc85ad9bde3e15f147a7e326e0dd01)
include(FetchContent)
FetchContent_Declare(bsx_luajit
    GIT_REPOSITORY https://github.com/LuaJIT/LuaJIT.git
    GIT_TAG ${BSX_LUAJIT_COMMIT}
    GIT_PROGRESS FALSE)
FetchContent_MakeAvailable(bsx_luajit)
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${bsx_luajit_SOURCE_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE lj_revision OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE lj_revision_result)
if(NOT lj_revision_result EQUAL 0 OR NOT lj_revision STREQUAL BSX_LUAJIT_COMMIT)
    message(FATAL_ERROR "LuaJIT source must be the pinned Git revision ${BSX_LUAJIT_COMMIT}.")
endif()

# msvcbuild builds in its source directory. Use a private copy, including .git
# for upstream's version generator; leave a FetchContent source override intact.
set(lj_build "${CMAKE_CURRENT_BINARY_DIR}/luajit")
set(lj_lib "${lj_build}/src/lua51.lib")
file(MAKE_DIRECTORY "${lj_build}/src")
get_filename_component(vc_aux "${CMAKE_C_COMPILER}/../../../../../../../Auxiliary/Build" ABSOLUTE)
if(NOT EXISTS "${vc_aux}/vcvars64.bat")
    # VS generators provide the installation path even outside a developer prompt.
    set(vc_aux "${CMAKE_GENERATOR_INSTANCE}/VC/Auxiliary/Build")
endif()
if(NOT EXISTS "${vc_aux}/vcvars64.bat")
    message(FATAL_ERROR "Cannot locate vcvars64.bat for the selected MSVC compiler: ${CMAKE_C_COMPILER}")
endif()
get_filename_component(vs_installer "${vc_aux}/../../../../../Installer" ABSOLUTE)
configure_file(cmake/build-luajit.cmd.in build-luajit.cmd @ONLY)
add_custom_command(OUTPUT "${lj_lib}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${bsx_luajit_SOURCE_DIR}" "${lj_build}"
    COMMAND cmd /d /c "${CMAKE_CURRENT_BINARY_DIR}/build-luajit.cmd"
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/build-luajit.cmd"
    COMMENT "Building pinned LuaJIT static, GC64, CHECKHOOK (no lua51.dll)"
    VERBATIM)
add_custom_target(bsx_luajit_build DEPENDS "${lj_lib}")
add_library(bsx_luajit_static STATIC IMPORTED)
set_target_properties(bsx_luajit_static PROPERTIES IMPORTED_LOCATION "${lj_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${lj_build}/src")
add_dependencies(bsx_luajit_static bsx_luajit_build)

add_library(bsx_lua_host STATIC host.cpp sandbox.cpp modules.cpp bus.cpp ui.cpp world_service.cpp json_module.cpp filesystem.cpp i18n.cpp manifest.cpp watcher.cpp console.cpp dev_bridge.cpp cosave.cpp request_observer.cpp policies.cpp rules.cpp clock_rate.cpp audio_module.cpp)
# Embed trusted helpers so they share the sandbox and cannot be replaced by a script file.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/abilities.lua")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/abilities.lua" BSX_ABILITIES)
# Split at paragraph boundaries to stay below MSVC's single literal limit.
string(REPLACE "\n\n" "\n\n)BSX_LUA\"\nR\"BSX_LUA(" BSX_ABILITIES "${BSX_ABILITIES}")
configure_file(cmake/abilities.hpp.in abilities_embedded.hpp @ONLY)
target_include_directories(bsx_lua_host PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(bsx_lua_host PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../include")
target_link_libraries(bsx_lua_host PRIVATE bsx_luajit_static bcrypt advapi32 winmm windowscodecs ole32)
target_compile_features(bsx_lua_host PUBLIC cxx_std_17)
target_compile_options(bsx_lua_host PRIVATE ${CDAL_WARNINGS} /bigobj)
target_compile_definitions(bsx_lua_host PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
set_target_properties(bsx_lua_host PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

enable_language(ASM_MASM)
add_library(bsx_lua_policy_detours STATIC policy_detours.cpp policy_detours.asm damage_pass.asm)
target_link_libraries(bsx_lua_policy_detours PUBLIC bsx_lua_host)
set_target_properties(bsx_lua_policy_detours PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
add_library(bsx_lua MODULE plugin.cpp cdal_adapter.cpp vfx_runtime.cpp camera_input_runtime.cpp hud_runtime.cpp blood_physics_runtime.cpp havok_powers_runtime.cpp combat_anim_runtime.cpp photo_pose_runtime.cpp)
target_link_libraries(bsx_lua PRIVATE bsx_lua_policy_detours)
target_link_libraries(bsx_lua PRIVATE bsx_lua_host cdal_runtime)
target_compile_options(bsx_lua PRIVATE ${CDAL_WARNINGS} /bigobj)
set_target_properties(bsx_lua PROPERTIES OUTPUT_NAME BSX.Lua PREFIX "" MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

# bsx-lua-run.exe: runs scripts offline with the real host and a stand-in for BSX (no game). In the SDK.
add_executable(bsx_lua_run tools/lua_run.cpp)
target_link_libraries(bsx_lua_run PRIVATE bsx_lua_host bsx_luajit_static bsx_lua_policy_detours)
target_compile_options(bsx_lua_run PRIVATE ${CDAL_WARNINGS})
target_compile_definitions(bsx_lua_run PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
set_target_properties(bsx_lua_run PROPERTIES OUTPUT_NAME bsx-lua-run MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

if(CDAL_BUILD_TESTS)
    # An offline run: a script without needs_ids ends on; one that needs an ID reports it, as in game.
    add_test(NAME bsx_lua_run_key_echo COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/key_echo" --seconds 2)
    set_tests_properties(bsx_lua_run_key_echo PROPERTIES TIMEOUT 20 PASS_REGULAR_EXPRESSION "key_echo \\(Key Echo\\): on")
    add_test(NAME bsx_lua_run_hello COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/hello" --seconds 1 --no-save)
    set_tests_properties(bsx_lua_run_hello PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "hello \\(Hello Lua\\): off: needs Game::Update \\(offline run: no game\\)")
    add_test(NAME bsx_lua_run_mock_appearance_studio COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/appearance_studio" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_appearance_studio PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "appearance_studio \\(Appearance Studio\\): on")
    add_test(NAME bsx_lua_action_examples COMMAND "${lj_build}/src/luajit.exe"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/action_examples.lua" "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME bsx_lua_run_mock_gameplay_tweaks COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/gameplay_tweaks" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_gameplay_tweaks PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "gameplay_tweaks \\(Gameplay Tweaks\\): on")
    add_test(NAME bsx_lua_state_examples COMMAND "${lj_build}/src/luajit.exe"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/state_examples.lua" "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME bsx_lua_run_mock_world_controller COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/world_controller" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_world_controller PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "world_controller \\(World Controller\\): on")
    add_test(NAME bsx_lua_panel_examples COMMAND "${lj_build}/src/luajit.exe"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/panel_examples.lua" "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME bsx_lua_run_mock_hud_overlay COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/hud_overlay" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_hud_overlay PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "hud_overlay \\(HUD Overlay\\): on")
    add_test(NAME bsx_lua_run_mock_zero_code_balance_pack COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/zero_code_balance_pack" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_zero_code_balance_pack PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "zero_code_balance_pack \\(Zero-Code Balance Pack\\): on")
    add_test(NAME bsx_lua_run_mock_wardrobe_presets COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/wardrobe_presets" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_wardrobe_presets PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "wardrobe_presets \\(Wardrobe Presets\\): on")
    add_test(NAME bsx_lua_run_mock_smart_town_sprint COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/smart_town_sprint" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_smart_town_sprint PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "smart_town_sprint \\(Smart Town Sprint\\): on")
    add_test(NAME bsx_lua_run_action_inspector COMMAND bsx_lua_run
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/action_inspector" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_action_inspector PROPERTIES PASS_REGULAR_EXPRESSION "Layer 0 recovery")
    add_test(NAME bsx_lua_run_arc_beacon COMMAND bsx_lua_run
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/arc_beacon" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_arc_beacon PROPERTIES PASS_REGULAR_EXPRESSION "Arc Beacon.*on"
        FAIL_REGULAR_EXPRESSION "shortcut unavailable|last error|needs Changes approval")
    add_test(NAME bsx_lua_abilities COMMAND "${lj_build}/src/luajit.exe"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/abilities.lua" "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME bsx_lua_effect_examples COMMAND "${lj_build}/src/luajit.exe"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/effect_examples.lua" "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME bsx_lua_run_mock_multi_file_kit COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/multi_file_kit" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_multi_file_kit PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "multi_file_kit \\(Multi-File Kit\\): on")
    add_test(NAME bsx_lua_run_mock_world_explorer_api6 COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/world_explorer_api6" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_world_explorer_api6 PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "world_explorer_api6 \\(World Explorer \\(API 6\\)\\): on")
    add_test(NAME bsx_lua_run_mock_api7_showcase COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/api7_showcase" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_api7_showcase PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "api7_showcase \\(API 7 Showcase\\): on")
    add_test(NAME bsx_lua_run_mock_camera_gamepad_studio COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/camera_gamepad_studio" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_camera_gamepad_studio PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "camera_gamepad_studio \\(Camera & Gamepad Studio\\): on")
    add_test(NAME bsx_lua_run_mock_zero_code_camera_pack COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/zero_code_camera_pack" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_zero_code_camera_pack PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "zero_code_camera_pack \\(Zero-Code Camera Pack\\): on")
    add_test(NAME bsx_lua_run_mock_adaptive_hud_demo COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/adaptive_hud_demo" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_adaptive_hud_demo PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "adaptive_hud_demo \\(Adaptive HUD Studio\\): on")
    add_test(NAME bsx_lua_run_mock_zero_code_hud_pack COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/zero_code_hud_pack" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_zero_code_hud_pack PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "zero_code_hud_pack \\(Zero-Code HUD Pack\\): on")
    add_test(NAME bsx_lua_havok_controls COMMAND "${lj_build}/src/luajit.exe"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/havok_controls.lua"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/havok_physics_ragdoll_blood")
    add_test(NAME bsx_lua_run_mock_havok_physics_ragdoll_blood COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/havok_physics_ragdoll_blood" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_havok_physics_ragdoll_blood PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "havok_physics_ragdoll_blood \\(Havok Physics, Ragdoll & Blood Control\\): on")
    add_test(NAME bsx_lua_run_mock_zero_code_blood_physics_pack COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/examples/zero_code_blood_physics_pack" --mock-world --fast --seconds 1)
    set_tests_properties(bsx_lua_run_mock_zero_code_blood_physics_pack PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "zero_code_blood_physics_pack \\(Zero-Code Blood & Physics Pack\\): on")
    add_test(NAME bsx_lua_run_mock_crimson_frame COMMAND bsx_lua_run "${CMAKE_CURRENT_SOURCE_DIR}/cookbook/crimson_frame" --mock-world --fast --seconds 1)
    add_test(NAME bsx_lua_photo_studio_presets
        COMMAND "${lj_build}/src/luajit.exe" "${CMAKE_CURRENT_SOURCE_DIR}/tests/photo_studio_presets.lua"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/cookbook/crimson_frame")
    add_test(NAME bsx_lua_photo_studio_session
        COMMAND "${CMAKE_COMMAND}" "-DRUNNER=$<TARGET_FILE:bsx_lua_run>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/photo_studio_session.cmake")
    set_tests_properties(bsx_lua_photo_studio_presets bsx_lua_photo_studio_session PROPERTIES TIMEOUT 20)
    set_tests_properties(bsx_lua_run_mock_crimson_frame PROPERTIES TIMEOUT 20
        PASS_REGULAR_EXPRESSION "crimson_frame \\(Crimson Frame\\): on")
    add_executable(bsx_lua_tests tests/host_tests.cpp tests/policy_registers.asm)
    target_link_libraries(bsx_lua_tests PRIVATE bsx_lua_host bsx_luajit_static bsx_lua_policy_detours)
    target_compile_options(bsx_lua_tests PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CDAL_WARNINGS}>" "$<$<COMPILE_LANGUAGE:CXX>:/bigobj>")
    target_compile_definitions(bsx_lua_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        BSX_LUA_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/examples")
    set_target_properties(bsx_lua_tests PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    foreach(case sandbox filesystem memory timeout_interpreted timeout_jit isolation manifest lifecycle modules game inventory reads world_reads world_requirements_path world_requirements_terms definition_browse positions player_state waypoints read_perf read_cache scope_reads snapshot_provider focused_player character_changed server_commands world_service api4 ui where_am_i examples config reload debounce reload_capacity
                 libraries request_events world_ready combat_events after_events changes_permissions changes_native requests request_observer equip_toggle
                 use_item use_item_after quick_potion
                 stat_requests heal_hotkey policies policy_chain weather_dial
                 inventory_snapshots inventory_snapshot_races outfits inventory_dump
                 native_permissions native_memory native_patches native_faults native_limits native_finalizers rules_engine native_rules rule_examples rule_examples_more rule_examples_gap api8 api9 api10 bus_service console dev_bridge keys cosave i18n diagnostics)
        add_test(NAME bsx_lua_${case} COMMAND bsx_lua_tests ${case}
            "${CMAKE_CURRENT_BINARY_DIR}/test-data/${case}")
        set_tests_properties(bsx_lua_${case} PROPERTIES TIMEOUT 20)
    endforeach()
    add_executable(bsx_lua_photo_pose_core_tests tests/photo_pose_core_tests.cpp)
    target_compile_features(bsx_lua_photo_pose_core_tests PRIVATE cxx_std_20)
    target_compile_options(bsx_lua_photo_pose_core_tests PRIVATE ${CDAL_WARNINGS})
    add_test(NAME bsx_lua_photo_pose_core COMMAND bsx_lua_photo_pose_core_tests)
    set_tests_properties(bsx_lua_photo_pose_core PROPERTIES TIMEOUT 20)
    if(CDAL_BUILD_BSX)
        add_executable(bsx_lua_integration_tests tests/integration_tests.cpp)
        target_link_libraries(bsx_lua_integration_tests PRIVATE bsx_loader)
        target_compile_options(bsx_lua_integration_tests PRIVATE ${CDAL_WARNINGS})
        add_dependencies(bsx_lua_integration_tests bsx_lua cdal_fixture)
        add_test(NAME bsx_lua_integration COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_integration.py"
            $<TARGET_FILE:bsx_lua_integration_tests> $<TARGET_FILE:bsx_lua>
            "${CDAL_FIXTURE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/test-data/integration")
        set_tests_properties(bsx_lua_integration PROPERTIES TIMEOUT 20
            ENVIRONMENT "PYTHONPATH=${PROJECT_SOURCE_DIR}/python"
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
    endif()
endif()
