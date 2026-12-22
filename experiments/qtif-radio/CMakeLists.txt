cmake_minimum_required(VERSION 3.25)
project(ivx_qtif_radio_experiment LANGUAGES CXX)

# Exploratory standalone CMake entry. A qualified IVX implementation must
# invoke Qt CMake behind Bazel and use the pinned toolchain from ivx-hmi.
find_package(Qt6 6.12 REQUIRED COMPONENTS Core Qml InterfaceFramework)
qt_standard_project_setup(REQUIRES 6.12)

# Modern Qt IF generation; Neptune 3's qmake project is not copied.
qt_ifcodegen_add_qml_module(ivx_radio_feature
    IDL_FILES radio.qface
    TEMPLATE frontend
)

# Simulation only. This backend is native Qt generated code, NOT the future
# bounded WASM adapter or independent radio-service implementation.
qt_ifcodegen_add_plugin(ivx_radio_simulator
    IDL_FILES radio.qface
    TEMPLATE backend_simulator
)
