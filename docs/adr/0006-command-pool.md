# 6. Public CommandPool with Recycled Command Buffer Objects

Date: 2026-07-14
Author: Vladyslav Deviatkov
Status: Accepted

## Context

Command buffer creation sits on the per-frame path, but until now its cost differed per backend and was not
controllable by the application:

- **Metal / noop** heap-allocated a full wrapper object (command buffer + three inline encoders + resource batcher
  wiring) on every `createCommandBuffer()`.
- **Vulkan** already recycled driver objects through a fixed, queue-owned ring of 64 `VkCommandPool` slots, but the
  wrapper object was still heap-allocated per call, and the ring's capacity was not tunable.
- **OpenGL** recycled wrapper objects through a device-level pool, but each wrapper's `CommandAllocator` arena starts
  at 2 KiB and grows by doubling **during recording** — i.e. reallocations on the hot path until a steady state is
  reached, with no way to pre-size it.

Applications with a known frame structure (N command buffers per frame, roughly constant recorded size) had no way to
preconstruct command buffer wrappers and reserve their recording storage for reuse.

## Decision

Introduce a public `CommandPool` resource, created via `Device::createCommandPool(CommandPoolCreateInfo)`:

- `commandQueue` — the queue the pool serves; pooled command buffers must be submitted on it.
- `maxCommandBuffers` — hard capacity; the backend command buffer objects and recycler bookkeeping are preallocated,
  and allocation from an exhausted pool returns `nullptr` (after one submission-tracker reclaim attempt).
- `commandMemorySize` — per-command-buffer CPU command storage reservation for backends that record into CPU memory;
  recording within the reservation never allocates.

Command buffer creation **requires** a pool: `CommandBufferCreateInfo` contains a mandatory `commandPool` field,
mirroring how `DescriptorSet` references `DescriptorPool` (and how command buffers are allocated in explicit graphics
APIs generally). The former `commandQueue` field is removed — the pool determines the queue association, exposed via
`CommandBuffer::getCommandQueue()`. Allocation goes through the existing `Device::createCommandBuffer()` factory
rather than a second entry point on the pool. The object is recycled after its final reference is released; in retained
mode, the submission tracker may hold that reference until GPU completion. The deleter also holds a reference to the
pool, so the pool cannot die before its command buffers. The public contract nevertheless requires the application to
keep the pool alive until all of its command buffers have been released and their GPU work has completed.

Explicit reuse without a release/allocate round trip is available at both granularities:
`CommandBuffer::reset()` discards one recording and returns the buffer to the recording-ready state, and
`CommandPool::reset()` does the same for every command buffer currently allocated from the pool. Both require all
encoders to be ended and prior GPU work to have completed.

Pool creation behavior is configured with `CommandPoolCreateFlags` — the kind of configuration explicit APIs hang
off command pools, but named and specified by RHI semantics rather than any backend's bits:

- `AllowCommandBufferReset` — individual `CommandBuffer::reset()` must be opted into at pool creation; pool-wide
  reset and release-to-pool recycling are always available. This keeps the common case (whole-frame recycling)
  explicit about never being reset piecemeal.
- `Transient` — the pool's command buffers are single-use. Backends stop retaining recording storage that grew
  beyond `commandMemorySize` when a buffer is recycled (OpenGL shrinks the command arena back to the
  reservation) and select native allocation strategies for short-lived recordings (Vulkan creates the pool-wide
  native pool transient and releases command storage on every reset).
- `UnretainedResources` — disables automatic strong-reference retention for all command buffers allocated from the
  pool. The application must keep each submitted command buffer and every resource referenced by its recording alive
  until the GPU completes that submission. Keeping this policy pool-scoped makes ownership and release behavior
  uniform for every object sharing the pool's allocation and synchronization domain.

Implementation is shared, not per-backend:

- `common::CommandBufferRecycler<CB>` — a generic bounded free-list of wrapper objects; it replaces OpenGL's former
  device-level recycler and its duplicate bookkeeping.
- `common::RecycledCommandPool<CB>` — the generic public-pool implementation on top of the recycler, used by the
  in-process Metal, Vulkan, OpenGL, and noop backends.
- Vulkan maps the public pool to **one native `VkCommandPool`**. `CommandPool::reset()` is one
  `vkResetCommandPool`, while `Transient` selects the native transient allocation strategy and releases reusable
  recording storage during reset. Native individual-reset capability is enabled when public individual reset is
  requested or when SnapRHI retains submissions. The latter is an internal recycling requirement: the public
  `CommandBuffer::reset()` operation remains rejected unless `AllowCommandBufferReset` was requested.
- A Vulkan pool with `UnretainedResources` and without `AllowCommandBufferReset` does not request native individual
  reset. When the application releases the final RHI command-buffer reference, the wrapper calls
  `vkFreeCommandBuffers` and returns to the recycler with no native allocation; its next acquisition allocates a new
  native command buffer. This is safe because unretained mode leaves final release on the application thread, and the
  public contract requires the GPU work to be complete and all operations in that pool's synchronization domain to
  be externally serialized. Every other flag combination resets and reuses the existing native command buffer.
- Allocation, recording (including submission finalization), reset, final command-buffer release or destruction, and
  pool destruction are one external-synchronization domain for a pool and all command buffers allocated from it.
  The recycler mutex protects internal bookkeeping but is not an application-level thread-safety guarantee. Use one
  pool per recording thread. The former Vulkan queue-owned slot ring and its lease indirection are deleted outright;
  the queue owns no command-recording state.
- With slow validation enabled, unretained recordings collect weak observations of referenced resources. Submission
  copies those observations and a weak observation of the command buffer into the submission tracker together with
  its completion fence. Destruction first observes an expired weak reference, then reports it only if a subsequent
  fence poll confirms that the submission is still incomplete. The tracker never takes a strong command-buffer or
  resource reference in unretained mode. A record remains visible while an asynchronous reclaimer waits on its fence,
  so validation cannot miss that interval.
- Reusing wrapper objects means reusing their inline encoder instances across recordings. All backend encoders
  re-initialize their per-pass state in `beginEncoding` (audited for Metal and Vulkan; OpenGL already relied on this),
  so no encoder reconstruction is needed.

## Consequences

- Pool-owned recording objects are recycled without wrapper allocation. Vulkan reuses its native pool storage, and
  OpenGL avoids arena growth while recording stays within `commandMemorySize`. Returning a `std::shared_ptr` still
  uses the API's ordinary shared-ownership bookkeeping.
- **Breaking API change:** every `createCommandBuffer()` caller must create a pool first; there is no non-pooled
  path anymore, and the legacy per-backend creation code (queue-owned Vulkan ring, OpenGL device-level recycler,
  per-call Metal/noop heap allocation) is deleted rather than kept alongside the pool path.
- **Breaking API change:** `CommandBufferCreateFlags` and the per-command-buffer flag field are removed.
  `UnretainedResources` moves to `CommandPoolCreateFlags`, so callers choose one retention policy per pool.
- `createCommandBuffer()` is nullable; callers must handle pool exhaustion.
- Backends that let the driver own command memory (Metal, Vulkan) ignore `commandMemorySize`; the reservation
  contract is phrased so this is correct ("recording within the reservation performs no allocation").
- Pool capacity is a hard bound per pool, sized by the application. The former Vulkan queue-wide cap of 64 in-flight
  command buffers no longer exists.
- Unretained Vulkan pools without individual reset return native command-buffer storage on final RHI release. This
  reduces storage lifetime but makes the next acquisition perform a native allocation; retained and individually
  resettable pools keep native allocations for reuse.

## Alternatives Considered

- **`CommandPool::createCommandBuffer()` as a second creation entry point.** Rejected: resources are created via
  `Device::create*()` throughout the API, and `DescriptorSet`/`DescriptorPool` already established the
  reference-the-pool-in-the-create-info pattern.
- **Mirroring `VkCommandPoolCreateFlagBits` names and bit values.** Rejected: public headers must stay
  backend-agnostic. The equivalent capabilities exist as RHI-named `CommandPoolCreateFlags`
  (`AllowCommandBufferReset`, `Transient`, `UnretainedResources`) whose documented semantics are RHI's own; backends
  map them to native behavior where one exists and implement them directly where none does.
- **Keeping `UnretainedResources` on `CommandBufferCreateInfo`.** Rejected: command-buffer allocation, recycling,
  destruction, and synchronization all belong to the pool. A pool-wide policy prevents wrappers sharing one pool
  from having inconsistent release behavior and makes the external ownership contract explicit at allocation-domain
  creation.
- **Strong-retaining unretained command buffers in slow validation.** Rejected: debug validation must diagnose the
  application's ownership mistakes without hiding them or changing when final release occurs. Weak submission
  snapshots preserve the production ownership model.
- **Optional pool with an implicit device-owned default pool.** Rejected: it keeps two creation paths alive forever
  and hides the sizing decision the pool exists to make explicit; a mandatory pool keeps one code path and one
  contract.
- **Growable pools.** Rejected: a hard `maxCommandBuffers` bound keeps backend object allocation out of the reuse path
  and makes exhaustion observable.
