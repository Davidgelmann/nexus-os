foreach(test tst_controlcentergaming tst_controlcenterpictures tst_controlcenterwindow)
    nexus_add_app_test(${test} control-center
        SOURCES controlcentertest.h mockdisks.h mockservices.h
        LIBRARIES Qt6::DBus
    )
endforeach()
target_compile_definitions(tst_controlcenterwindow PRIVATE
    UPDATE_CENTER_DESKTOP_FILE="${PROJECT_SOURCE_DIR}/apps/nexus-update-center/io.github.davidgelmann.NexusUpdateCenter.desktop"
)
nexus_add_app_test(tst_processes control-center)
nexus_add_app_test(tst_storage control-center
    SOURCES mockdisks.h
    LIBRARIES Qt6::DBus KF6::KIOCore
)
nexus_add_app_test(tst_systemmonitor control-center)
