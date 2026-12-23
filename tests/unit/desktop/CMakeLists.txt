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
