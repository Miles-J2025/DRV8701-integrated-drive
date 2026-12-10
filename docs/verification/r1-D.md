# R1 independent safety review — Issue #16

Candidate 8dcbdbbdbb6ce5f2b6204fa3444d3f51c93f0414, tree bd1ee07eeb75f9face49062334f1e3872289876f; no production modifications. Evidence is partial, release verdict BLOCK. Do not flash or load-test R1.

## Executed
Host GCC14.2 C99 -Wall -Wextra -Werror -pedantic UBSan. Four actual production translation units: handset Rocker.c + Menu.c, car vehicle_control.c + parameters.c. Fifteen actual headers, all blob hashes verified (tests/d/r1/evidence.log). The radio transmit stub feeds the exact four bytes into real VehicleControl_SetJoystickPacket; vehicle Communication_Task10ms, NRF PHY, real BSP, actual interrupts, OLED and INA transport are not linked. Flash pages simulated with Linux mmap; one injected halfword write failure. Test-only fixture applies verified mapping via real B API before A init, does not bypass ARM. Both pulse settings built and 10 named cases run each: **12 pass, 8 fail**, the 8 failures are the same 4 ADC fault cases across 2 builds. No UBSan diagnostic. Production=0; test-only pulse=1. No real PWM or electrical power cut. The pulse=1 binary was run before adding a preprocessor guard around wheel() helper; the guard only excludes it with pulse=0. Exact compiled final joint.c for pulse=0 matches f734dedaa77b2b9108517158c79678bc78062af1.

Reproduce from Linux checkout with GCC/Clang: sh tests/d/r1/run.sh. Expected R1 nonzero exit. Repository path wrapper unexecuted here because no complete checkout. Raw compiler invocation and stdout/exit per case in evidence.log. No baseline execution on R1.

Existing wrappers: sh tests/a/run.sh, sh tests/b/run.sh, python tests/c/run_host.py --out /tmp/r1-c, python tests/d/run.py audit/selftest — **BLOCKED** full checkout unavailable (git ls-remote DNS failure). GitHub connector can read text but cannot directly populate container. Per-file verified partial transfer used instead. D audit-equivalent subset executed against ten actual files (0 matches); not full Python audit/selftest. No AXF, Keil or real board available. Original reports are historical group evidence only.

## Release blockers / findings

**R1-D-01 P0 C+A, executed, S02/S03/S27/S29. False neutral from invalid ADC enables drive.**
Handheld Core/Src/Rocker.c lines 39–49 initializes axes to zero before validity check, ignores ADC DMA start status (lines 12–15). Menu.c lines 46–60 sends every 25 ms regardless of ADC validity. VehicleControl_SetRemoteCommand lines 256–280 considers the axes legitimate, grants after >=200 ms and >=5 samples; explicit ARM still required. Host recover case: first ten zero-axis packets, then two full-throttle packets; mode REMOTE=3, permit REMOTE_DRIVE=1, target (300,300), PWM stub (50,50). All-invalid cases also get permit, with zero target. Valid noncenter control correctly remains ARM_WAIT. Minimal fix: Rocker exposes validity (valid only new completed ADC sample and successful calibration/start), Menu suppresses control TX when invalid or uses reserved invalid-axis code (suppression preferred for legacy compatibility), no fabricated zero or replay. A must reject invalid frame/reset neutral evidence and ensure no refresh of last_drive. Add tests for invalid sample while driving, recovery with noncenter, true neutral then explicit re-ARM. Existing 4-byte wire format unchanged. No release until both production and bench test variants pass. No actual RF or vehicle movement claimed.

**R1-D-02 P0 A, static high-confidence, S02. Batch coalescing can discard nonneutral evidence.**
Communication.c lines 294–310 drains up to 3 packets, only sends last valid axes to VehicleControl_SetRemoteCommand. Invalid frame resets neutral history, but an earlier VALID noncenter packet followed by neutral in same drain is overwritten. Repeated buffered [noncenter,neutral] batches within the 75ms window can appear to A as continuous neutral for 200ms. In ARM_WAIT and any stable-neutral gate, process every noncenter observation as reset; only latest fresh frame should set motion target (not replay queued drive). Conservative reset if freshness/order unknown. Test actual Communication_Task10ms against queued noncenter/neutral pairs, mixed invalid and unknown field, gaps and FIFO backlog. Not executed as Communication.c not linked in joint harness; static finding, no claimed physical incident.

**R1-D-03 P1 A+C, executed terminal/API + static UI, S24. SAVE LATER incorrectly reported as abort.**
Panel.c 138 maps SAVE LATER to CAL_CANCEL; vehicle_control.c 493–495 sets CAL_ABORT (21) even after successful apply. Real A+B joint cal output terminal=21; config remains verified and dirty (correct), output zero and locked (correct). UI.c 264–267 labels CAL_ABORT as CAL ABORTED/CHECK FAULT. Fix distinguish successful applied-not-saved completion vs genuine abort, retain RAM dirty and old Flash; e.g. CAL_CANCEL in CAL_SAVE enters CAL_DONE with explicit dirty display and CAL_EXIT lock, other cancel paths unchanged. Test UI on real terminal snapshot, retry failed save, save/skip both complete, power cycle restores old record. Do not change public ABI without total controller approval.

**R1-D-04 P1 A/total control, static, S20/S30. Deadline is software tick, not independent watchdog.**
App_1msTick calls safety tick in SysTick; control deadline 40ms. R1 Core/Src/main.c init does not initialize/feed IWDG; tree has IWDG headers but no driver source or application watchdog implementation found. A PRIMASK masks both output commits, checks raw fault before/between/after; simulated persistent raw fault pass does not model short nFAULT pulse and pending EXTI nor physical timing. Flash erase/program can stall instruction fetch; no PWM is permitted during save but stop edge recognition and reset behavior require measurement. Add independent watchdog with validated safe reset path; verify actual worst-case I2C/SPI/Flash and interrupt-latency budgets. No claims of hardware emergency stop.

**R1-D-05 P2 B/C, static review, S25/S26.** B uses 200ms RPM timestamp/50ms data-tick gap and 300ms per-channel power expiry, UI uses 500ms plus valid bits. Effective stricter B validity dominates if getters called each frame; not a confirmed inconsistency. Test stale values, timer rollover, disconnected peripheral; RPM zero cannot certify encoder continuity. B DataTick10ms calls PowerMonitor_Service10ms before final control commit; two I2C transactions nominal 2ms each + actual HAL internal BUSY/timeout paths and OLED page transfer must be measured. Need timed faults, not HAL stub timing as proof.

Additional static positives: frozen D0–D4 codes, token/lo/hi format and map bits agree across headers; UI uses V17_Request and snapshots; no legacy motion CLI match in 10-file scan. Linker source LR/ER 0x08000000 length 0xF800 and uvprojx useFile=1 uses scatter file; last two pages reserved by source configuration, still require actual target link map. No physical or complete firmware PASS.

## Scenario status (subchecks, not full acceptance)
| ID | R1 evidence |
|---|---|
| S01 | host PASS_SUBCHECK no explicit ARM, neutral/noncenter |
| S02 | FAIL host false neutral; static queue-coalescing finding |
| S03 | host PASS_SUBCHECK actual neutral grant; unsafe false-neutral counterpart FAIL |
| S04 | static UI ownership; actual browsing not run |
| S05 | host PASS_SUBCHECK held bit; queue/physical keys pending |
| S06 | host PASS_SUBCHECK sustained raw fault after first write; ISR race/physical pending |
| S07 | host PASS_SUBCHECK loss/reconnect |
| S08 | pending fault ACK/CLEAR/unlock |
| S09 | pending dual faults and held key unlock |
| S10 | pending explicit disarm |
| S11 | host PASS_SUBCHECK immediate 300→150 output stub + active B |
| S12 | host PASS_SUBCHECK increase rejected |
| S13 | pending zero-limit restore |
| S14 | pending legal/invalid CLI; real B validation review |
| S15 | pending random mix on R1 |
| S16 | pending reversal and source transitions |
| S17 | pending exchanged physical wheel mapping |
| S18 | pending reverse/swap combinations |
| S19 | pending NONE/BOTH/UNSURE |
| S20 | host pulse expiry tested; interrupt deadline, blocked OLED and fault cancel pending |
| S21 | host stale context and no automatic right output; physical UI pending |
| S22 | host PASS_SUBCHECK crossed counts -6500/+10000 produce CPR1300/2000, distinct sign |
| S23 | pending invalid multi-channel/turns |
| S24 | host PASS_SUBCHECK one failed halfword write + reinit restores 300; skip-save terminal FAIL P1; full cut sweep pending |
| S25 | static freshness review; measured estimator pending |
| S26 | static expiry review; disconnected INA test pending |
| S27 | FAIL false neutral interpreted as valid control; invalid frame aging pending |
| S28 | host rejects save while driving; incoming radio during actual save pending |
| S29 | FAIL invalid ADC source frames; common field definitions agree; actual RF/response stale token pending |
| S30 | static watchdog gap; wrap/real reset pending |
| S31 | host stale context rejection; actual UI queue pending |
| S32 | host production pulse disabled; static CLI removal; real CLI dispatch pending |

No full 32-scenario PASS asserted. Priority: fix D-01/D-02 before any bench drive; D-03 terminal semantics; D-04 watchdog/timing and actual Keil/AXF; then rerun independent group wrappers and expand joint test through actual vehicle communication/Panel/Power/BSP. No need to wait for these fixes to submit this evidence. No main/candidate modifications, no merge.
