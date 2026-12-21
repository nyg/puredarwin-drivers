add_kext_bundle(BroadcomFullMAC.kext INFO_PLIST Info.plist KERNEL_PRIVATE
    BUNDLE_IDENTIFIER io.github.nyg.driver.BroadcomFullMAC BUNDLE_VERSION 1.0.0)
set_property(TARGET BroadcomFullMAC.kext PROPERTY OUTPUT_NAME BroadcomFullMAC)
set_property(TARGET BroadcomFullMAC.kext PROPERTY CXX_STANDARD 14)

target_sources(BroadcomFullMAC.kext PRIVATE
    NygBroadcomFullMAC.cpp
    BroadcomChip.cpp
    BroadcomRings.cpp
    BroadcomWiFi.c)
set_source_files_properties(BroadcomWiFi.c PROPERTIES COMPILE_OPTIONS
    "-include;${CMAKE_CURRENT_SOURCE_DIR}/../IO80211Family/compat/pd80211_compat.h;-Wno-sign-compare;-Wno-unused-parameter;-Wno-unused-function;-Wno-missing-field-initializers;-Wno-shadow;-Wno-cast-qual;-Wno-strict-prototypes")

target_include_directories(BroadcomFullMAC.kext PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../IO80211Family
    ${CMAKE_CURRENT_SOURCE_DIR}/../IO80211Family/compat
    ${CMAKE_CURRENT_BINARY_DIR}/../IO80211Family/shim-include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Platform/IOPCIFamily/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../xnu/EXTERNAL_HEADERS)
target_link_libraries(BroadcomFullMAC.kext PRIVATE xnu_kernel_private_headers)
target_compile_definitions(BroadcomFullMAC.kext PRIVATE __PRIVATE_SPI__)
target_compile_options(BroadcomFullMAC.kext PRIVATE
    -Wno-sign-conversion -Wno-implicit-int-conversion -Wno-shorten-64-to-32)
add_dependencies(BroadcomFullMAC.kext IO80211Family.kext)

install(TARGETS BroadcomFullMAC.kext DESTINATION System/Library/Extensions COMPONENT BaseSystem)
