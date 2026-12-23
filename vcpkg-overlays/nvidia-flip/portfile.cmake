# Overlay port (Aurore, ADR-0052 Decision 3): vcpkg has no port of FLIP and NVIDIA publishes no GitHub release.
# The commit has version 1.7. Moving it can change the scores: tests/test_aurore_cli.cpp holds those of
# NVIDIA's own tool at this commit.
set(VCPKG_BUILD_TYPE release) # header-only

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO NVlabs/flip
    REF 6540b718977062a930874cd054e82b866a2e8a70
    SHA512 3830422eb6bec3ff97da28bf357edc8ea67d89ba3b6abb3b589035d01b748a045b22c50850d79ccd89abc68d0ba9928fa99e6fa74f982538b3bd91783f10bdb9
)

# In a directory of its own: the header defines the macros Max and Min.
file(INSTALL "${SOURCE_PATH}/src/cpp/FLIP.h" DESTINATION "${CURRENT_PACKAGES_DIR}/include/nvidia-flip")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
