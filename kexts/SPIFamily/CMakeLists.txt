add_library(SPIFamilyHeaders INTERFACE)
target_include_directories(SPIFamilyHeaders INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(PUREDARWIN_KEXT_HEADERS_ONLY)
    return()
endif()

add_kext_bundle(SPIFamily.kext INFO_PLIST Info.plist KERNEL_PRIVATE
    BUNDLE_IDENTIFIER io.github.nyg.iokit.SPIFamily BUNDLE_VERSION 1.0.0)
set_property(TARGET SPIFamily.kext PROPERTY OUTPUT_NAME SPIFamily)
set_property(TARGET SPIFamily.kext PROPERTY CXX_STANDARD 14)

target_sources(SPIFamily.kext PRIVATE NygSPIController.cpp)
target_link_libraries(SPIFamily.kext PRIVATE SPIFamilyHeaders xnu_kernel_private_headers)


install(TARGETS SPIFamily.kext DESTINATION System/Library/Extensions COMPONENT BaseSystem)
