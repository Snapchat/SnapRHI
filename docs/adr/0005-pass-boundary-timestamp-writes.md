# 5. Pass-Boundary Timestamp Writes

Date: 2026-06-25
Author: Vladyslav Deviatkov
Status: Accepted

Supersedes the timestamp *write* mechanism of [ADR-0002](0002-timestamp-query-support.md). The
capability flag, `QueryPool` creation, reset semantics, and nanosecond retrieval contract from
ADR-0002 are unchanged.

## Context

ADR-0002 exposed timestamp writes as a mid-stream encoder call,
`CommandEncoder::writeTimestamp(queryPool, query, TimestampLocation)`, recording a timestamp at an
arbitrary point within an encoding scope. This maps cleanly to Vulkan (`vkCmdWriteTimestamp`) and
OpenGL (`glQueryCounter`), but it cannot be implemented on Apple Silicon Metal:

- Apple GPUs support only `MTLCounterSamplingPointAtStageBoundary`. They do **not** support
  `AtDrawBoundary` / `AtDispatchBoundary` / `AtBlitBoundary`, which is exactly what the mid-encoder
  `sampleCountersInBuffer:atSampleIndex:withBarrier:` requires.
- Stage-boundary sampling must be configured on the **pass descriptor before the encoder is
  created** — i.e. before any mid-stream `writeTimestamp` call could run. A timestamp request that
  only arrives mid-encoder therefore cannot be honored.

Since Apple Silicon is a primary Metal target, the mid-stream model is unimplementable there. A
portable model must let backends know the timestamp requests at encoder-begin time.

## Decision

Make the **pass/encoder-boundary** model the portable default, and keep a **fine-grained inline
write** as a capability-gated complement. A boundary timestamp pair is requested when an encoder
begins, naming a query pool and the slots to write at the start and end of the scope:

```cpp
struct PassTimestampWrites {
    QueryPool* queryPool = nullptr;                       // null => no timestamps for this scope
    uint32_t beginningOfPassWriteIndex = TimestampWriteUnused;
    uint32_t endOfPassWriteIndex      = TimestampWriteUnused;
};
```

- **Render**: `RenderPassBeginInfo` / `RenderingInfo` gain a `timestampWrites` field.
- **Compute / Blit**: gain a `beginEncoding(const PassTimestampWrites&)` overload.
- The boundary model is supported wherever `QueueFamilyProperties::isTimestampQuerySupported` is true
  (including Apple Silicon). This is the same model WebGPU adopted (`GPURenderPassTimestampWrites`)
  for the same Apple constraint, and it is backend-agnostic: it describes *when* (scope start/end)
  rather than *how* any backend samples.

In addition, `CommandEncoder::writeTimestamp(QueryPool*, uint32_t query)` is retained for measuring a
span **between individual commands**, gated by a new
`QueueFamilyProperties::isInlineTimestampWriteSupported` capability. It is honored on Vulkan and
desktop OpenGL and is a no-op where unsupported (notably Apple Silicon Metal, which can only sample
at stage boundaries). The original `TimestampLocation` enum (Start/End → top/bottom-of-pipe) is
removed; inline writes record once all prior commands complete (bottom of pipe).

### Backend mapping

- **Metal**: configure stage-boundary sample-buffer attachments on the render/compute/blit pass
  descriptor. `QueryPool` wraps an `MTLCounterSampleBuffer` over the timestamp counter set; results
  are resolved with `resolveCounterRange:` and scaled from GPU ticks to nanoseconds using a
  `sampleTimestamps:gpuTimestamp:` CPU↔GPU correlation measured once at device creation (≈1.0 on
  GPUs that already report nanoseconds). Requires macOS 11 / iOS 14 (the floor for pass-descriptor
  sample-buffer attachments); otherwise `isTimestampQuerySupported` is false and `createQueryPool`
  returns `nullptr`. Inline writes use `sampleCountersInBuffer:atSampleIndex:withBarrier:`, which
  requires draw/dispatch/blit-boundary sampling — present on e.g. Intel Macs, absent on Apple
  Silicon — so `isInlineTimestampWriteSupported` reflects that and the call is a no-op there.
- **Vulkan**: boundary — `vkCmdWriteTimestamp(TOP_OF_PIPE)` at scope begin and `(BOTTOM_OF_PIPE)` at
  scope end; inline — `vkCmdWriteTimestamp(BOTTOM_OF_PIPE)` at the call site.
  `isInlineTimestampWriteSupported` = `isTimestampQuerySupported`.
- **OpenGL / OpenGL ES**: `glGenQueries` for the pool; both boundary and inline writes are recorded
  as deferred commands and replayed as `glQueryCounter(GL_TIMESTAMP)` at the command-buffer flush;
  results read back via `glGetQueryObjectui64v` (already nanoseconds). Gated on timer-query support
  (`isInlineTimestampWriteSupported` = `isTimestampQuerySupported`); GLES surfaces `GL_GPU_DISJOINT`
  events as the `Disjoint` result.
- **noop and other backends without query-pool support**: query pools remain disabled
  (`createQueryPool` returns `nullptr`); boundary and inline requests are ignored.

## Consequences

- Timestamp profiling works on Apple Silicon via the portable boundary model, which the previous
  mid-stream-only model could not support.
- Portable code uses pass-boundary timestamps and runs everywhere; fine-grained per-command timing is
  still available via inline `writeTimestamp` where `isInlineTimestampWriteSupported` is true.
- Two capabilities to reason about: `isTimestampQuerySupported` (boundary) and the stricter
  `isInlineTimestampWriteSupported` (inline). Callers must check the latter before relying on inline
  writes, which are silently no-ops otherwise.
- Breaking API change: `TimestampLocation` is removed and `writeTimestamp` loses its location
  parameter; boundary callers migrate to `PassTimestampWrites`.

## Alternatives Considered

1. **Boundary-only (drop mid-stream entirely).** Initially taken, then revised: it removed useful
   fine-grained timing on backends that support it (Vulkan, desktop GL). The final design keeps inline
   `writeTimestamp` as a capability-gated complement instead.
2. **Keep only mid-stream `writeTimestamp`.** Rejected: cannot be implemented on Apple Silicon (the
   sample buffer must be attached to the pass descriptor before the encoder exists), so it can't be
   the portable primitive.
3. **Vulkan/OpenGL-only timestamps (no Metal).** Rejected: defeats the cross-platform profiling goal.
