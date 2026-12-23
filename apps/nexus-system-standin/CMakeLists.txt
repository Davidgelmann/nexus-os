qt_add_library(nexus-system STATIC)
qt_add_qml_module(nexus-system URI Nexus.System VERSION 1.0 SOURCES nexusservice.cpp nexusservice.h)
target_include_directories(nexus-system PUBLIC .)
target_link_libraries(nexus-system PUBLIC Qt6::Core Qt6::Qml Qt6::DBus)
