qt_add_executable(tst_nexusui tst_nexusui.cpp)
target_link_libraries(tst_nexusui PRIVATE Qt6::QuickTest nexus-shell-module nexus-warnings)
nexus_link_qml_plugins(tst_nexusui nexus-shell-moduleplugin nexus-uiplugin)
target_compile_definitions(tst_nexusui PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME tst_nexusui COMMAND tst_nexusui)
set_tests_properties(tst_nexusui PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 60)
