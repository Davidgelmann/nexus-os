nexus_add_app_test(tst_welcomesetup welcome)
nexus_add_app_test(tst_welcomewindow welcome)
nexus_add_app_test(tst_welcomepictures welcome)
nexus_add_app_test(tst_welcomeservices welcome)

# Runs the real program the way the autostart entry does.
add_dependencies(tst_welcomesetup nexus-welcome)
target_compile_definitions(tst_welcomesetup PRIVATE WELCOME_PROGRAM="$<TARGET_FILE:nexus-welcome>")
