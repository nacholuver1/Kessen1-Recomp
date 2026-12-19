# Independent Stage A review

**Overall verdict: Static build feasibility demonstrated. Stage A acceptance withheld.** Two reported A1 REPRICE triggers and one A4 STOP+REPORT trigger remain open. The evidence supports proceeding to a separately authorized diagnostic Stage B, subject to the conditions below.

Review based on the supplied reports, without independent inspection of the underlying artifacts.

| # | Severity | Finding and evidence required to settle it |
|---|---|---|
| 1 | **Critical** | **A4 stop trigger was explained away.** K2 sharing an unhandled ordinal establishes a shared deficiency. It does not establish harmlessness in K1. Retain STOP until explicitly dispositioned. Supply K1 driver call paths, expected return semantics and timeout consequences for both drivers. |
| 2 | **Critical** | **The proposed `#39 → 1` fix is speculative.** A nonzero return may bypass a necessary readiness check. Establish the original ordinal's semantics from CDVDMAN disassembly, including side effects and caller expectations. Test ready, busy and failure states. |
| 3 | **High** | **A4 inventory is incomplete or unreconciled.** Eight ordinary loaded modules plus five unloaded modules account for 13 ordinary modules against the planned 14, plus two drivers. Supply the complete disc manifest and per-module import/export matrix, separating IOPRP members. |
| 4 | **High** | **A4 arithmetic fails.** KESSOUND reports 59 imports but 32 + 27 + 1 = 60. Recompute mutually exclusive resolution categories from raw records. Verify actual export slots, load order and handler behavior. Include `#51` in Stage B diagnostics. |
| 5 | **High** | **A1 data-word limit changed population.** The plan specifies `.rodata`, whereas the report combines `.rodata/.data`. The original 2% result cannot be determined from 306/6,907. Supply section-specific numerators and denominators. Retain provisional REPRICE. |
| 6 | **High** | **The revised data-word rule risks circular validation.** Missing block starts can disappear from the denominator precisely because recovery missed them. Sampled packet/float contexts cannot clear all 306 words. Supply exhaustive per-word classifications using independent provenance, references and disassembly. Keep ambiguous cases unresolved. |
| 7 | **High** | **A1 switch REPRICE is conservative but defensible.** The original wording requires mapping, without explicitly requiring proven bounds. All 339 sites are mapped, but 15 extents remain uncertain. Preserve the reported REPRICE and establish caller-derived index ranges or independently verified table boundaries. |
| 8 | **High** | **Runtime fallback safety is overstated.** Registration of known targets says nothing about targets beyond clipped tables. The four label-only entries also require reconciliation with the registration claim. Supply per-site generated dispatch paths and demonstrate valid fallback destinations. |
| 9 | **High** | **A2 dropped-branch PASS is narrower than implied.** The return-class counts reconcile exactly, supporting the generated-code scan. It cannot detect a source branch omitted without a marker, incorrect delay-slot handling or an incorrect registered destination. Supply source-to-generated control-flow reconciliation and representative semantic checks. |
| 10 | **High** | **Function-row accounting fails.** The listed final categories total 35,686, leaving 47 of 35,733 unexplained. Reconcile the final CSV, overlapping rows, trimmed tails, emitted functions and registration map by address. |
| 11 | **Medium** | **A2 recompilation and linked-library PASS are supported.** A DLL satisfies the original alternative. No host execution, ABI compatibility, registration behavior or guest correctness was measured. Suppressed compiler warnings cannot establish warning cleanliness. |
| 12 | **Medium** | **A3 names PASS survives the denominator discrepancy.** Even 222/244 = 91.0%, above threshold. Reconcile the missing reference name and distinguish analyzer matches from correct bindings, signatures and implementations. |
| 13 | **Medium** | **A3 candidates PASS as specified.** The disassembly is substantive. Frame pacing remains uncertain because clearing an already-zero counter can introduce an extra vblank. Trace counter reloads, interrupts, swaps and controlled pad transitions. |
| 14 | **Medium** | **A5 census PASS is supported at identification level.** The 124-file correction is legitimate. Codec evidence is strong, but decoding, channel interleave, interlaced presentation and synchronization remain untested. Verify the manifest and decode representative variants, including GED_5 and GOP. |
| 15 | **Medium** | **Calibration is partially complete.** Global string overlap and individual constants do not fulfill string-reference-set and constant-table comparisons. At `0x378000`, near-match is 0.5%, while 1.2% uses the weaker threshold. Supply corrected metrics and the requested structural comparisons. |
| 16 | **Low** | **Operational compliance is self-reported.** Fifteen workers are compatible with eight-core affinity. Idle versus BELOW_NORMAL descriptions differ. Supply execution logs, affinity inheritance, session timing and K2 write-isolation evidence if formal compliance is required. |

### Conditions before Stage B

17. **Critical — Governance.** Explicitly accept or resolve the A4 stop and document the A1 repricing decision, including revised effort and residual uncertainty. Obtain separate runtime authorization.  
18. **High — Freeze acceptance criteria.** Preserve original Stage A outcomes. Treat revised limits as prospective diagnostic criteria. Define test scenarios, coverage requirements, timeout thresholds and failure handling before launch.  
19. **High — Instrument first.** Log all 15 uncertain switches, unknown dispatches, missing imports, `#39/#51` calls, timeouts and fallback returns. Distinguish unexecuted sites from successful sites.  
20. **High — Establish the runtime baseline.** Verify host/guest ABI, memory mapping, registration, interrupt delivery and watchdog behavior. Preserve an unmodified baseline before applying speculative fixes.

**Recommendation: CONDITIONAL GO for instrumented diagnosis only after explicit stop disposition.** The reports demonstrate a viable native build pipeline. They do not yet establish runtime compatibility or justify the claimed negligible residual cost.
