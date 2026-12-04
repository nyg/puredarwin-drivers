add_kext_bundle(AppleSPITopcase.kext INFO_PLIST Info.plist KERNEL_PRIVATE
    BUNDLE_IDENTIFIER io.github.nyg.driver.AppleSPITopcase BUNDLE_VERSION 1.0.0)
set_property(TARGET AppleSPITopcase.kext PROPERTY OUTPUT_NAME AppleSPITopcase)
set_property(TARGET AppleSPITopcase.kext PROPERTY CXX_STANDARD 14)

target_sources(AppleSPITopcase.kext PRIVATE NygAppleSPITopcase.cpp)
target_link_libraries(AppleSPITopcase.kext PRIVATE SPIFamilyHeaders xnu_kernel_private_headers)


install(TARGETS AppleSPITopcase.kext DESTINATION System/Library/Extensions COMPONENT BaseSystem)
