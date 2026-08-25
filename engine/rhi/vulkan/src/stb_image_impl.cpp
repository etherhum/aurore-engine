// Single translation unit that provides the stb_image implementation
// (header-only library), mirroring vma_impl.cpp's pattern for VMA.
// stb_image is used for 2D texture decode (T004, spec 0003 Q1).
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
