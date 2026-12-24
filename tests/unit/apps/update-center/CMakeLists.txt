find_package(KF6 REQUIRED COMPONENTS Archive)
find_package(Qt6 REQUIRED COMPONENTS Concurrent)

nexus_add_app_test(tst_updatestate update-center)
nexus_add_app_test(tst_updatehistory update-center LIBRARIES KF6::Archive)
nexus_add_app_test(tst_updatecenterwindow update-center SOURCES mockservices.cpp)
