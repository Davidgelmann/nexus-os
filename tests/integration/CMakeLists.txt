# Needs a compositor and OpenGL, so CTest does not know it.
# Run it through glass-rendering.sh.
qt_add_executable(tst_glassrendering tst_glassrendering.cpp)
target_link_libraries(tst_glassrendering PRIVATE Qt6::Test nexus-shell-module nexus-warnings)
nexus_link_qml_plugins(tst_glassrendering nexus-shell-moduleplugin nexus-uiplugin)
target_compile_definitions(tst_glassrendering PRIVATE
    SCREENSHOT_DIR="${CMAKE_BINARY_DIR}/screenshots")
