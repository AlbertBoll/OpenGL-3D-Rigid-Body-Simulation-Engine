# Stage 4B publication qualification

**The Owner approved the Stage 4B inspection report with its documented limitations. Publication is held at Stage 3E.** The subsequent affected-workload comparison found a new relative performance miss. The inspected executable and receiver remain available with their original identities. [Owner inspection report](PHASE_42_STAGE_4B_OWNER_INSPECTION.md) · [Qualified measurements](../../logs/pre_editor/phase-42/stage-4b/closure/qualification.json)

| Authored Bistro | Parked FPS | P95 / P99 ms | Moving FPS | P95 / P99 ms | First presentation | Peak board |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Fixed Stage 3A | 122.93 | 9.39 / 12.23 | 126.56 | 9.06 / 11.40 | 29.11 s | 3,324 MiB |
| Predecessor Stage 3E | 115.82 | 13.07 / 19.47 | 124.13 | 12.31 / 17.99 | 27.65 s | 3,324 MiB |
| 4B, probe off | 119.60 | 11.79 / 17.23 | 129.00 | 11.00 / 15.51 | 27.77 s | 3,324 MiB |
| 4B, local specular on | 103.81 | 11.93 / 15.60 | 118.10 | 9.39 / 10.31 | 30.54 s | 3,331 MiB |

Both measured states passed the absolute targets. Parked average FPS fell **10.36% versus Stage 3E and 15.55% versus Stage 3A**, exceeding the 5% allowance. Parked P95/P99 increased 2.54/3.36 ms versus Stage 3A, above the 0.47/0.61 ms allowances. Moving FPS fell 6.68% versus Stage 3A and 4.86% versus Stage 3E. The same-binary off/on comparison also showed lower average FPS with the feature enabled. Its moving tails improved. Each state has 2,000 consecutive verified external submission intervals after 120 warm submissions. The original specular-only GPU replay recorded scene medians of 11.61/11.25/11.14/11.25 ms in off/on/on/off order. [External collector](../../logs/pre_editor/phase-42/stage-4b/closure/qualify.py) · [GPU replay](../../logs/pre_editor/phase-42/stage-4b/visits-result.json)

The runs used the saved Bistro showcase camera, an identical private profile seed, the external LG display, a 1600 × 960 client, a fixed physical 1920 × 1080 target, 4× MSAA and High shadows. They retained the authored light rig. Sampled process-local WDDM peak rose from 2,974.22 to 2,980.53 MiB, and board peak rose by 7 MiB. These are one sampled opening and one parked/moving visit per arm. A first predecessor visit lost its process-memory sample. An initial probe-off motion trace filled the recorder. The table uses complete visits with verified contiguous submissions and zero event loss. The frozen 32-light stress fixtures have no local probe and retain the published Stage 3E dispositions. [Stage 3E checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-3e.json)

The publication guard requires a passing result or a specific Owner disposition for the newly measured regression. The source reversal, reviewed bytes, protected installation, index and published predecessor remain available for that decision. [Frozen candidate](../../logs/pre_editor/phase-42/stage-4b/closure/candidate.json)
