# Optional experiment. Never bundle the plugin with the normal loader.
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CDAL_BUILD_HOOKS)
    message(FATAL_ERROR "Focus recovery requires MSVC x64 and CDAL hooks")
endif()

function(configure_focus target)
    target_include_directories(${target} PRIVATE src ../src ../lua)
    target_link_libraries(${target} PRIVATE bsx_headers cdal_runtime)
    target_compile_definitions(${target} PRIVATE CDAL_SHARED)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_options(${target} PRIVATE /utf-8 /W4 /WX /EHsc)
endfunction()

add_library(FocusLoadTrace MODULE src/FocusLoadTrace.cpp)
configure_focus(FocusLoadTrace)

if(CDAL_BUILD_TESTS)
    add_executable(bsx_focus_tests tests/test.cpp)
    configure_focus(bsx_focus_tests)
    add_test(NAME bsx_focus_recovery COMMAND bsx_focus_tests)
    set_tests_properties(bsx_focus_recovery PROPERTIES TIMEOUT 60
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:cdal_runtime>")
endif()
