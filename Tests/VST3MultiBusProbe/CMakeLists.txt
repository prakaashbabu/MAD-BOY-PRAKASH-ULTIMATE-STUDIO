smtg_add_vst3plugin(MBP_VST3_MultiBus_Probe
    source/probe_cids.h
    source/probe_processor.h
    source/probe_processor.cpp
    source/probe_controller.h
    source/probe_controller.cpp
    source/probe_entry.cpp
    source/version.h
)

target_include_directories(MBP_VST3_MultiBus_Probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source")
target_link_libraries(MBP_VST3_MultiBus_Probe PRIVATE sdk)
smtg_target_configure_version_file(MBP_VST3_MultiBus_Probe)

# The SDK validator is excluded from the default SDK build, so make its
# dependency explicit for this opt-in CI-only probe.
add_custom_target(MBP_VST3_MultiBus_Probe_ValidateBuild ALL)
add_dependencies(MBP_VST3_MultiBus_Probe_ValidateBuild
    validator MBP_VST3_MultiBus_Probe)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME MBP_VST3_MultiBus_Probe_Validator
    COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_SOURCE_DIR}/Tests/validate_vst3_multibus_probe.py"
            --build-root "${CMAKE_BINARY_DIR}")
