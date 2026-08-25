# Known Issues Registry

Severity levels: critical, high, medium, low.

## KI-0001 — No real GPU on GitHub Actions Windows runners (severity: medium)

GitHub Actions Windows runners do not expose a real GPU with Vulkan
driver support. As a consequence, for M2 (Vulkan RHI) onward:

- CI covers: build (MSVC + Clang, Debug/Release) and GPU-independent
  unit tests (e.g. `test_rhi_types.cpp`: handle/type correctness,
  barrier-description translation logic — no device/instance creation).
- CI does NOT cover: Vulkan instance/device creation, swapchain,
  rendering, or validation-layer output. These require manual
  verification on a machine with a real GPU before a rendering feature
  can be declared DONE (Constitution Section 6).
- Manual verification performed for M2 (2026-08-25): `triangle_demo`
  sample run on real hardware (AMD RX 7900 XTX), zero Vulkan validation
  warnings, clean shutdown (no leaked objects reported). RenderDoc frame
  capture also performed successfully (2026-08-25): see
  `docs/performance/renderdoc/triangle_demo_frame1257.rdc`.

Revisit if/when self-hosted runners with a real GPU become available.
