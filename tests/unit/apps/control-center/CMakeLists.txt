nexus_add_app_test(tst_controlcenterwindow control-center
    SOURCES mockdisks.h mockservices.h
    LIBRARIES Qt6::DBus
)
nexus_add_app_test(tst_processes control-center)
nexus_add_app_test(tst_storage control-center
    SOURCES mockdisks.h
    LIBRARIES Qt6::DBus KF6::KIOCore
)
nexus_add_app_test(tst_systemmonitor control-center)
