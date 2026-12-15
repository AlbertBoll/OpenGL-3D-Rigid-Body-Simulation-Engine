# Campaign C closure and production restoration

**15 December 2026 · Research completed · Production adoption deferred by the Owner**

The Owner declined this implementation because the memory savings did not justify the added complexity and restoration cost. The ordinary Editor again uses full texture residency, Campaign B’s resource architecture and the approved thumbnail cache.

## Restored build

Eight files were restored and the experimental header was archived. [All 972 source files and 1,312 inputs](../../logs/pre_editor/campaign-c-closure/restored.json) match [`pre-editor-thumbnail-cache-isolation-approved`](../../pre-editor-checkpoints/thumbnail-cache-isolation-approved.json) at `c19a2cbf218c03ce18d8b5d5bcf81c448272e7cd`.

| Check | Result |
| --- | --- |
| [Visual Studio 2022 Release x64 rebuild](../../logs/pre_editor/campaign-c-closure/build.log) | Zero warnings and errors. The executable differs from the approved build and control [only in two timestamp fields](../../logs/pre_editor/campaign-c-closure/executable-comparison.json). All 12 DLLs and 281 staged files match. Four static libraries were rebuilt. |
| [Single startup](../../logs/pre_editor/campaign-c-closure/startup/run.json) | The Editor [presented Sponza](../../logs/pre_editor/campaign-c-closure/startup/client.png) at 1920 × 1080 in 70.05 s, enabled input and exited with code 0. The [GPU ledger](../../logs/pre_editor/campaign-c-closure/startup/gpu-memory.csv) recorded zero refusals and zero live bytes at exit. |
| [Preview diagnostics](../../logs/pre_editor/campaign-c-closure/startup/opening.csv) | The known Kloppenheim sky preview error recurred. A scene-thumbnail signature error appeared near shutdown. The [texture bytes matched](../../logs/pre_editor/campaign-c-closure/startup/preview.json). The cause remains unknown and thumbnail saving was unverified. |

[Rebuilt Editor](../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) · [Matching package](../../logs/pre_editor/campaign-c-closure/restored-release.zip) · [Runtime manifest](../../logs/pre_editor/campaign-c-closure/release.json) · [Project and cleanup checks](../../logs/pre_editor/campaign-c-closure/cleaned.json)

Executable SHA-256 `c78c130d3442369f74cb509ca1f64a7a75f4b86f93fe36c6b1049555b3ad8682`

## Retained research

The [1,848-entry research archive](../../logs/pre_editor/campaign-c-closure/campaign-c-research.zip) preserves the original handoff, roadmap, candidate source, experiments and visual evidence. [All 844 original evidence files](../../logs/pre_editor/campaign-c/SHA256SUMS) remain in place. The [review](DEMAND_DRIVEN_TEXTURE_RESIDENCY_OWNER_REVIEW.md) now links to the archived implementation. [Candidate](../../logs/pre_editor/campaign-c/review.zip) · [Source changes](../../logs/pre_editor/campaign-c/review-source.zip) · [Full-residency control](../../logs/pre_editor/campaign-c/control.zip) · [Frame viewer](../../logs/pre_editor/campaign-c/views/compare.html).

- Stationary Bistro saved 21.33 MiB. Sampled Sponza and Warehouse saved zero. Stationary Windows GPU usage and opening peaks showed no reduction. The two first-use uploads cost 5.23–5.48 ms on the host.
- The candidate passed 8/8 absolute and 6/8 Recovery-relative submission windows. Moving Frontage missed P95 and P99. Stationary Terrace missed P99. Display pacing remains unqualified.
- No new visible residency regression was found in the samples. The Sponza return changed by up to 77 code values in both runs. [Temporal evidence](../../logs/pre_editor/campaign-c/views/detail.json), serious shadow and surface issues, slow switches and earlier failures remain on record.

[Integrity checks](../../logs/pre_editor/campaign-c-closure/recovery.json) confirm the [roadmap’s visual criteria and lighting strategy](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria) are unchanged. No qualification was repeated or waived. Shader Hot Reload remains unstarted. Nothing was staged, committed, tagged, pushed or published.
