# Nexus.System: the only client of the NEXUS D-Bus services. The shell and the
# applications use it instead of writing D-Bus code.
find_package(Qt6 6.10 REQUIRED COMPONENTS DBus)

qt_add_library(nexus-system STATIC)
qt_add_qml_module(nexus-system
    URI Nexus.System
    VERSION 1.0
    SOURCES
        src/dbusvalues.cpp
        src/dbusvalues.h
        src/interfacedescription.cpp
        src/interfacedescription.h
        src/nexusjob.cpp
        src/nexusjob.h
        src/nexusservice.cpp
        src/nexusservice.h
        src/servicevalues.cpp
        src/servicevalues.h
)

# The contract itself is compiled in, so types are known without asking the
# service. A new interface file needs no change here.
set(interfaces_dir "${PROJECT_SOURCE_DIR}/system/interfaces")
file(GLOB interface_files CONFIGURE_DEPENDS "${interfaces_dir}/*.xml")
qt_add_resources(nexus-system nexus-interfaces
    PREFIX "/nexus/interfaces"
    BASE "${interfaces_dir}"
    FILES ${interface_files}
)

target_include_directories(nexus-system PUBLIC src)
target_link_libraries(nexus-system
    PUBLIC Qt6::Core Qt6::Qml
    PRIVATE Qt6::DBus
)
