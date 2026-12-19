# Resource observations

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Accounting method](COSTS.md) · [Inputs, timings and solve list](../../../logs/pre_editor/static-lighting-visibility/finalCost/cost.json)

## Runtime in the Editor

Each interval has 2,000 consecutive frame-start differences in the observed Release Editor. FPS is 1,000 divided by mean milliseconds. Tails use nearest rank. Opaque and Masked are separate mean GPU timestamp intervals in ms. The counts are available timestamp pairs for each. No missing measurements are imputed. The last columns show counts above each mode’s proposed or historical tail thresholds, with 16.67 / 20 ms for Standard and 33.33 / 40 ms for High Fidelity. In range checks the mean FPS and both tails for this interval only. Presentation qualification, strict non-regression and Owner acceptance remain separate.

| Interval | FPS | P50 | P95 | P99 | Max | Opaque | Count | Masked | Count | Over 95 | Over 99 | In range |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza sWhole Standard](../../../logs/pre_editor/static-lighting-visibility/qS3Timing/summary.json) | 158.44 | 5.955 | 8.76 | 9.211 | 10.184 | 4.457 | 2000 | 0.001 | 2000 | 0 | 0 | Yes |
| [Sponza sWhole High](../../../logs/pre_editor/static-lighting-visibility/qS3Timing/summary.json) | 45.47 | 21.862 | 23.838 | 24.587 | 25.264 | 20.868 | 2000 | 0.001 | 2000 | 0 | 0 | Yes |
| [Sponza sRelit Standard](../../../logs/pre_editor/static-lighting-visibility/qS2Timing/summary.json) | 155.4 | 6.073 | 9.002 | 9.897 | 11.89 | 4.437 | 2000 | 0.001 | 2000 | 0 | 0 | Yes |
| [Sponza sRelit High](../../../logs/pre_editor/static-lighting-visibility/qS2Timing/summary.json) | 46.43 | 21.631 | 23.098 | 23.749 | 24.843 | 20.425 | 2000 | 0.001 | 2000 | 0 | 0 | Yes |
| [Bistro bComplete Standard](../../../logs/pre_editor/static-lighting-visibility/qB1Timing/summary.json) | 67.56 | 13.65 | 22.411 | 28.486 | 48.332 | 5.751 | 2000 | 1.502 | 2000 | 612 | 225 | No |
| [Bistro bComplete High](../../../logs/pre_editor/static-lighting-visibility/qB1Timing/summary.json) | 34.96 | 28.594 | 30.656 | 31.364 | 33.511 | 17.219 | 2000 | 10.899 | 2000 | 3 | 0 | Yes |


Separate snapshots bracket each interval. These measure the board including other processes. GPU clock, workload and temperature affect comparisons.

| Interval | Before MiB | °C | MHz | After MiB | °C | MHz |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza sWhole Standard](../../../logs/pre_editor/static-lighting-visibility/qS3Timing/summary.json) | 6835 | 84 | 1620 | 6835 | 85 | 1440 |
| [Sponza sWhole High](../../../logs/pre_editor/static-lighting-visibility/qS3Timing/summary.json) | 6977 | 86 | 1470 | 6976 | 87 | 1425 |
| [Sponza sRelit Standard](../../../logs/pre_editor/static-lighting-visibility/qS2Timing/summary.json) | 6849 | 84 | 1515 | 6849 | 86 | 1455 |
| [Sponza sRelit High](../../../logs/pre_editor/static-lighting-visibility/qS2Timing/summary.json) | 6959 | 84 | 1470 | 6959 | 86 | 1410 |
| [Bistro bComplete Standard](../../../logs/pre_editor/static-lighting-visibility/qB1Timing/summary.json) | 5395 | 86 | 1620 | 5395 | 87 | 1455 |
| [Bistro bComplete High](../../../logs/pre_editor/static-lighting-visibility/qB1Timing/summary.json) | 5701 | 86 | 1350 | 5701 | 87 | 1395 |


## Startup and changes

All times here are in **seconds**. Input is the initial Standard scene opening trace to input enabled. Each other value is the longest start-to-start frame gap overlapping the command window up to the next click, shortcut or capture. Multiple numbers show successive requests. Shader setup, synchronous asset validation, file reads, resource changes and unrelated stalls can all contribute. Cache warmth differs. Waiting between commands is outside the individual frame gaps. These observations do not isolate switch duration or measure display latency.

| Selection | Input | High Fidelity | Undo | Redo |
| --- | ---: | ---: | ---: | ---: |
| [Sponza sWhole](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS3/actions.csv) | 19.07 | 2.459 | 1.977 | 2.671 |
| [Sponza sRelit](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/actions.csv) | 27.416 | 9.061 | 3.181 | 2.587 |
| [Bistro bComplete](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB1/actions.csv) | 73.423 | 10.697 / 2.115 | 1.114 | 2.111 |


## Admission and overlap

MiB throughout. The three stores are additional to the verified base. Peak is incremental and includes the transfer allowance. Live lighting includes all existing lighting. Minimum free is the lowest reading immediately after a verified transfer in this process. Managed peak spans the whole visit and includes the other engine resources. The last reading is at clean shutdown. Device availability and the engine ledger are independent checks.

| Visit | Coefficients | Geometry | Detail | Sum | Peak | Live lighting | Min free | Reserve | Managed peak | Exit |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza sWhole](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS3/GEngine.log) | 34.11 | 37.33 | 69.15 | 140.59 | 142.59 | 203.45 | 1148.48 | 1024.0 | 6227.84 | 0 |
| [Sponza sRelit](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/GEngine.log) | 30.56 | 35.72 | 57.1 | 123.38 | 125.38 | 186.24 | 1151.35 | 1024.0 | 6210.63 | 0 |
| [Bistro bComplete](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB1/GEngine.log) | 121.12 | 61.62 | 122.65 | 305.39 | 367.01 | 336.83 | 2316.23 | 1024.0 | 4937.68 | 0 |


## Measured transport work

Work here refers to sWhole, bCrown and tWhole. Only sWhole is the review selection. The Bistro frame times used the earlier bComplete on qObserve1. The interrupted bPilotAll run is excluded from both totals. It produced no complete estimate.

Selected jobs include earlier experimental layouts that actually supplied samples to the chosen file, extra positions and joint validation work inside those jobs. The Temple pilot is charged in full even though only part was reused. Entries count repeated positions and independent angular pilots again. All includes the other closed point solves with comparable records, including competing layouts, calibration and held-out controls. These are sums of actual CPU Cycles elapsed time including setup. They omit geometry generation, packing, old approved bakes, separate path replays and beauty references. They cannot predict a clean production build or an incremental update.

| Scene | Entries | Paths | Hours | All paths | All hours |
| --- | ---: | ---: | ---: | ---: | ---: |
| Bistro | 3,929,495 | 8,047,605,760 | 4.66 | 8,677,963,776 | 5.3 |
| Sponza | 3,532,966 | 7,235,514,368 | 3.52 | 7,563,083,776 | 3.78 |
| Temple | 6,145,673 | 12,586,338,304 | 6.75 | 13,231,968,256 | 7.17 |
