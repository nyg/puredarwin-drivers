add_kext_bundle(AppleSPITopcase.kext INFO_PLIST Info.plist KERNEL_PRIVATE
    BUNDLE_IDENTIFIER io.github.nyg.driver.AppleSPITopcase BUNDLE_VERSION 1.0.0)
set_property(TARGET AppleSPITopcase.kext PROPERTY OUTPUT_NAME AppleSPITopcase)
set_property(TARGET AppleSPITopcase.kext PROPERTY CXX_STANDARD 14)

target_sources(AppleSPITopcase.kext PRIVATE NygAppleSPITopcase.cpp NygAppleSPITopcaseHID.cpp NygTopcaseTrackpad.cpp)
target_include_directories(AppleSPITopcase.kext PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../IOHIDFamily/IOHIDSystem
    ${CMAKE_CURRENT_SOURCE_DIR}/../IOHIDFamily/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../IOHIDFamily/IOHIDFamily
    ${CMAKE_CURRENT_SOURCE_DIR}/../IOHIDFamily
)
target_link_libraries(AppleSPITopcase.kext PRIVATE SPIFamilyHeaders xnu_kernel_private_headers)
target_compile_options(AppleSPITopcase.kext PRIVATE
    "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/../IOHIDFamily/include/pd_hid_compat.h")

install(TARGETS AppleSPITopcase.kext DESTINATION System/Library/Extensions COMPONENT BaseSystem)
