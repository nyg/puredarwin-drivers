add_kext_bundle(USBConfigSelect.kext INFO_PLIST Info.plist KERNEL_PRIVATE
    BUNDLE_IDENTIFIER io.github.nyg.driver.USBConfigSelect BUNDLE_VERSION 1.0.0)
set_property(TARGET USBConfigSelect.kext PROPERTY OUTPUT_NAME USBConfigSelect)
set_property(TARGET USBConfigSelect.kext PROPERTY CXX_STANDARD 14)

target_sources(USBConfigSelect.kext PRIVATE USBConfigSelect.cpp)
target_link_libraries(USBConfigSelect.kext PRIVATE IOUSBFamilyHeaders xnu_kernel_private_headers)

install(TARGETS USBConfigSelect.kext DESTINATION System/Library/Extensions COMPONENT BaseSystem)
