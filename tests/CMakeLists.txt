find_package(Qt6 6.10 REQUIRED COMPONENTS Test QuickTest)

add_subdirectory(integration)
add_subdirectory(unit/desktop)
add_subdirectory(unit/qml)
add_subdirectory(unit/system)
