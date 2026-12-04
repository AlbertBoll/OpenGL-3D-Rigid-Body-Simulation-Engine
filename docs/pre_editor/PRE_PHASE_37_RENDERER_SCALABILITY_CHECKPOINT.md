# Renderer scalability checkpoint before Phase 37

The Owner passed the final visual and functional review of the ordinary Release x64 Editor and accepted the resize correction and its bounded performance evidence for publication. The reviewed executable has SHA-256 `934bf2495ee97c172f62a60f7c7cf3560fd234f282a16bdbfd2940a9b4e082ae`. The checkpoint is a direct child of the published Phase 36 commit `f4b62f723f507f0b07c59f10854daa06ed238257` and carries the separate annotated tag `pre-editor-renderer-scalability-checkpoint`. The source membership, installed runtime identities and historical evidence digests are in the [checkpoint manifest](../../pre-editor-checkpoints/renderer-scalability.json).

## Delivered implementation

The renderer reuses scene preparation, shared geometry arenas, CPU-built indirect draws, per-draw data and persistent GPU object records. Shadow submission uses conservative caster ranges, vertex-stage layer selection, exact cache generations and partial dirty-layer updates. Sparse and depth-sliced Forward lighting share the material receiver. The depth prepass runs adaptively. The Editor retains independent mesh bounds, picking and per-view shadow handling.

Large-scene loading uses bounded parallel preparation, content-verified texture reuse, eligible lossless RG8 storage and an evictable derived texture and mip cache. The Content Browser uses incremental indexing and schedules visible thumbnails. Match Viewport and Render Scale frame the image continuously while a splitter moves. The Editor coalesces physical attachment replacements. Fixed and Custom views retain their authored extent. The reviewed ordinary Release build recorded zero warnings and zero errors.

## Two Views after splitter release

| Bistro Interior – Lighting Stress | Reference FPS | Candidate FPS | Frame P95, reference → candidate | Frame P99, reference → candidate |
| --- | ---: | ---: | ---: | ---: |
| Historical comparison, candidate first | 97.79 | 88.93 | 11.65 → 12.97 ms | 14.04 → 16.69 ms |
| Reverse order, reference first | 93.44 | 95.73 | 12.46 → 11.77 ms | 14.30 → 12.59 ms |

Both Editors restored 916 × 451 and fixed 1920 × 1080, rendered one view and reused the other. The reverse comparison did not reproduce the slowdown. Opaque draw grouping differed between its two processes before and after the drag. **Strict whole-frame non-regression remains INCONCLUSIVE.** The earlier slowdown and the measured zero-pixel jitter on the stationary image edge both remain on record.

## Large-scene objective and exceptions

The objective remains sustained **60 FPS**, frame P95 at most **16.67 ms** and P99 at most **20 ms** on the RTX 3070 Laptop 8 GiB. The four permanent Lighting Stress scenes retain original content, 32 contributing lights, six independent mixed shadow owners, concurrent camera/light/caster motion, fixed 1920 × 1080, 4× MSAA, 16× AF and High shadows.

The last four-scene comparison used the preceding ordinary resize build `a9fc404d`. These historical values keep their original executable attribution.

| Scene | FPS | Frame P95 | Frame P99 |
| --- | ---: | ---: | ---: |
| Sponza Day | 53.83 | 19.44 ms | 20.08 ms |
| Sponza Night | 67.87 | 15.95 ms | 16.86 ms |
| Bistro Interior | 74.80 | 15.00 ms | 18.31 ms |
| Bistro Exterior | 54.38 | 20.11 ms | 21.09 ms |

- Sponza Day and Bistro Exterior remain below the objective. The raw Bistro Exterior loss and Sponza Night CPU-tail increase retain their original results and inconclusive causal attribution. Sponza VRAM headroom and cold first use remain constraints.
- Historical Work Lamp selected-camera-motion performance remains **FAILED**, cause **INCONCLUSIVE**. The shared-budget Bistro moving-frame failure stands. In the integration comparison, Warehouse stationary P95 and Work Lamp stationary, motion and selected P95/P99 exceeded their secondary tolerances. Those limits continue to apply prospectively.
- First-use responsiveness, CPU tails, strict single-view and whole-frame parity, frame pacing, and swap-interval observations retain their recorded limitations. Fresh-process Sponza loading remains inconclusive. First cache population historically took 50.12 s against 37.47 s for PNG-only opening. Warm reuse and cold thumbnail admission are separate findings.
- Moving-light edge aliasing remains **INCONCLUSIVE** after Point and Spot Cast Shadow comparisons. The earlier intermittent shadow flashing investigation closed after the Owner observed normal quality. Its root cause remains unverified. Object-property editing remains deferred.
- **OD-11 remains INCONCLUSIVE. Formal performance qualification remains SUSPENDED.** Acceptance covers this checkpoint and its documented exceptions. Future regressions retain their existing gates. The previously published Phase 36 dispositions also remain in force. [Phase 36 acceptance](PHASE_36_PUBLICATION_REVIEW_01.md)
