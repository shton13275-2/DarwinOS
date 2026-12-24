cmake_minimum_required(VERSION 3.21)

project(DarwinOSLite VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Concurrent Test)

qt_standard_project_setup()

qt_add_executable(DarwinOSLite
    src/main.cpp
    src/vm_config.h
    src/vm_config.cpp
    src/config_store.h
    src/config_store.cpp
    src/virtualization_backend.h
    src/virtualization_backend.cpp
    src/qemu_backend.h
    src/qemu_backend.cpp
    src/qemu_executable_finder.h
    src/qemu_asset_provisioner.h
    src/qemu_asset_provisioner.cpp
    src/host_capabilities.h
    src/host_capabilities.cpp
    src/runtime_state.h
    src/runtime_state.cpp
    src/vm_lifecycle_controller.h
    src/vm_lifecycle_controller.cpp
)

target_link_libraries(DarwinOSLite PRIVATE Qt6::Widgets Qt6::Concurrent)

set_target_properties(DarwinOSLite PROPERTIES
    WIN32_EXECUTABLE TRUE
)

include(CTest)

if(BUILD_TESTING)
    qt_add_executable(VmConfigTests
        tests/vm_config_tests.cpp
        src/vm_config.h
        src/vm_config.cpp
        src/config_store.h
        src/config_store.cpp
        src/virtualization_backend.h
        src/virtualization_backend.cpp
        src/qemu_backend.h
        src/qemu_backend.cpp
        src/qemu_asset_provisioner.h
        src/qemu_asset_provisioner.cpp
        src/host_capabilities.h
        src/host_capabilities.cpp
        src/runtime_state.h
        src/runtime_state.cpp
        src/vm_lifecycle_controller.h
        src/vm_lifecycle_controller.cpp
    )

    set_target_properties(VmConfigTests PROPERTIES
        WIN32_EXECUTABLE FALSE
    )

    target_include_directories(VmConfigTests PRIVATE src)

    target_link_libraries(VmConfigTests PRIVATE
        Qt6::Core
        Qt6::Test
    )

    # Let Qt Test use its default text logger; avoid custom output routing.
    add_test(NAME VmConfigTests COMMAND VmConfigTests -o ${CMAKE_CURRENT_BINARY_DIR}/VmConfigTests.txt,txt -v2)
endif()
