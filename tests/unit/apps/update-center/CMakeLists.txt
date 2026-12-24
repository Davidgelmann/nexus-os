find_package(KF6 REQUIRED COMPONENTS Archive)
find_package(Qt6 REQUIRED COMPONENTS Concurrent)

nexus_add_app_test(tst_updatestate update-center)
nexus_add_app_test(tst_updatehistory update-center LIBRARIES KF6::Archive)
foreach(test tst_updatecenterwindow tst_updatecenterpages)
    nexus_add_app_test(${test} update-center
        SOURCES mockservices.cpp updatecenterfixture.cpp updatecenterfixture.h)
endforeach()
