function(nexus_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test nexus-warnings ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        TIMEOUT 60)
endfunction()

nexus_add_test(tst_systemreaders nexus-shell-core)
nexus_add_test(tst_appearancesettings nexus-shell-module)
nexus_add_test(tst_shellwindow nexus-shell-module)
nexus_link_qml_plugins(tst_shellwindow nexus-shell-moduleplugin nexus-uiplugin)
# Rendered pages are kept as build artifacts for visual review.
target_compile_definitions(tst_shellwindow PRIVATE
    SCREENSHOT_DIR="${CMAKE_BINARY_DIR}/screenshots")

nexus_add_test(tst_startup)
add_dependencies(tst_startup nexus-shell)
target_compile_definitions(tst_startup PRIVATE
    NEXUS_SHELL="$<TARGET_FILE:nexus-shell>"
    CMAKE_PROGRAM="${CMAKE_COMMAND}"
    BUILD_DIR="${CMAKE_BINARY_DIR}")
set_tests_properties(tst_startup PROPERTIES TIMEOUT 120)
