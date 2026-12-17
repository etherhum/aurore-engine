# Research: 0042 - Editor automation

Status: shared with 0041 (2026-12-12, 0040:T005 `/objective`).

The agent-tooling objective's research covers both features: [0041 research](../0041-agent-harness/research.md) (MCP transports and SDKs, determinism and capture, FLIP and reference storage, unattended GPU runs, entity identity). [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) records the decisions taken from it.

## T007 metric review (2026-12-16)

[FLIP](https://research.nvidia.com/publication/flip) estimates perceived differences when alternating images. The [single header](https://github.com/NVlabs/flip) limits integration cost, but a perceptual threshold can miss small technical changes. T006 matched PNG bytes in four runs on one RX 7900 XTX. Start with decoded channel differences and measure reproducibility per scene. Revisit perceptual scoring for Metal or repeated false positives across drivers. The human approved this change in the T007 discussion on 2026-12-16.

Each task re-verifies the code it touches; findings made during M41 are added here.

## T005c GPU pass timings

The [Khronos timestamp sample](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html)
explains counter precision and overlapping pipeline intervals. Use the universal
queue's valid bits for wraparound and multiply elapsed ticks by the physical
device's nanosecond period. A zero bit count leaves the label without a time.
[Query result availability](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetQueryPoolResults.html)
alone cannot distinguish an old result from a new submission whose reset has
yet to run. Check the submission fence before collecting the slot.

With RenderDoc 1.45 on Windows, the default capture stack reported presentation
errors in overlay render passes. The standalone editor was clean. Loading the
same SDK validation layer before RenderDoc for the capture process only also
produced a clean log. The [loader layer interface](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/docs/LoaderLayerInterface.md)
documents additional manifest search paths. The T005c ledger records the run.
