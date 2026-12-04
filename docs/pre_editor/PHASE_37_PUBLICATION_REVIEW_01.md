# Phase 37 Owner acceptance

The Owner approved Phase 37 with documented performance exceptions after manual visual and functional inspection of the ordinary Release Editor. Its SHA-256 is `0100fb0ab80c64f0b37f3553679fa41d9e80e3c7ac66abe0b86e5d5a9106bdaf`. The accepted scene has two independent Directional, two Point and two Spot shadow owners. The technical review records the six individual authoring checks, seventh-owner observation, shadow-depth comparisons and resource lifetime evidence. [Technical review](PHASE_37_REVIEW.md) · [Owner inspection guide](PHASE_37_OWNER_REVIEW.md)

| Accepted performance exception | Recorded outcome |
| --- | --- |
| Bistro Interior whole-frame comparison | **INCONCLUSIVE.** Frame P95 rose from 15.43 to 18.79 ms in the first pair. The reverse-order pair measured 15.35 to 14.94 ms. |
| Bistro Exterior frame tails | P95 rose from 20.18 to 20.99 ms and P99 from 20.90 to 21.43 ms in the recorded pair. |
| D0 dirty-shadow GPU time | All four large scenes exceeded the 3.5 ms P95 target. Candidate values ranged from 5.23 to 11.18 ms. |
| Sustained 60 FPS | Sponza Day averaged 51.06 FPS and Bistro Exterior 52.87 FPS at 1080p, 4× MSAA, 16× AF and High shadows. The 60 FPS, 16.67 ms P95 and 20 ms P99 objectives remain open. |

The Owner accepted these results for this publication. The original observations, historical exceptions and acceptance limits remain in force. OD-11 remains **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. The existing Milestone D integrated cost review and the deferred system-wide performance audit retain these findings. [Measurement record](PHASE_37_REVIEW.md#large-scene-measurements)

The parent is the published renderer scalability checkpoint `cc9b41362d883514aa3a0730157ccc0810b4b5f3`. Its parent is the approved Phase 36 commit `f4b62f723f507f0b07c59f10854daa06ed238257`. The Owner authorized removing two optional empty-line context markers from the predecessor patch for publication. Forward and reverse application reproduced the same publisher bytes. Both reviewed patch identities are retained in the acceptance evidence. [Predecessor activation](revisions/PHASE_37_RENDERER_SCALABILITY_PREDECESSOR_01/ACTIVATION.json)
