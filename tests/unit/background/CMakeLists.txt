# Tests of nexus-background and of nexus-session.
nexus_add_component_test(tst_background background)
nexus_add_bus_test(tst_picturechooser nexus-background-module)

nexus_add_test(tst_themesync nexus-session-core)
nexus_add_test(tst_shortcutparking nexus-session-core KF6::ConfigCore)
nexus_add_test(tst_sessionsync)
add_dependencies(tst_sessionsync nexus-session-sync)
target_compile_definitions(tst_sessionsync PRIVATE SESSION_SYNC="$<TARGET_FILE:nexus-session-sync>")

# Needs the palettes of Nexus.UI. Run it with NEXUS_UPDATE_COLOR_SCHEMES=1 to
# write the files again after a palette has changed.
nexus_add_test(tst_colorschemes Qt6::Quick)
nexus_link_qml_plugins(tst_colorschemes nexus-uiplugin)
target_compile_definitions(tst_colorschemes PRIVATE
    COLOR_SCHEMES="${PROJECT_SOURCE_DIR}/desktop/nexus-session/color-schemes")
