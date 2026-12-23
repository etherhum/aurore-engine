# Overlay port (Aurore, ADR-0051 Decision 3): the pinned vcpkg baseline has no metal-cpp. The commit is
# Apple's release/metal-cpp_macOS27.0.1_iOS27.0.1. Move it with Xcode's SDK.
set(VCPKG_BUILD_TYPE release) # header-only

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO apple/metal-cpp
    REF 8cdde68ae36a636c84cbb48ebcbc8f3b60251ea0
    SHA512 ca33c06becbd8c8f570c1ddd717651d869516f879446d43436963042b4ee104bccd4fa02d9ee7678e2edf3bdf45fad568972e4a1b4828f1c5ba2fc199e17b1aa
    # NS::SharedPtr sends retain and release to null, which Objective-C allows and C++ does not (0048:T005).
    PATCHES null-shared-ptr.patch
)

# In a directory of its own: only a target that asks for it can include Metal (ADR-0051).
file(INSTALL "${SOURCE_PATH}/Foundation" "${SOURCE_PATH}/Metal" "${SOURCE_PATH}/MetalFX" "${SOURCE_PATH}/QuartzCore"
    DESTINATION "${CURRENT_PACKAGES_DIR}/include/metal-cpp")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.txt")
