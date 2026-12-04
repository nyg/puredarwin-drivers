add_kext_bundle(IntelLPSSSPI.kext INFO_PLIST Info.plist KERNEL_PRIVATE
    BUNDLE_IDENTIFIER io.github.nyg.driver.IntelLPSSSPI BUNDLE_VERSION 1.0.0)
set_property(TARGET IntelLPSSSPI.kext PROPERTY OUTPUT_NAME IntelLPSSSPI)
set_property(TARGET IntelLPSSSPI.kext PROPERTY CXX_STANDARD 14)

target_sources(IntelLPSSSPI.kext PRIVATE NygIntelLPSSSPI.cpp)
target_link_libraries(IntelLPSSSPI.kext PRIVATE IOPCIFamilyHeaders SPIFamilyHeaders xnu_kernel_private_headers)


install(TARGETS IntelLPSSSPI.kext DESTINATION System/Library/Extensions COMPONENT BaseSystem)
