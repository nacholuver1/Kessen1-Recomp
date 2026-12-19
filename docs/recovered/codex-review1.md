# Independent review — Kessen I feasibility

**Verdict — Authorize a bounded technical investigation only.** The evidence does not establish that K1 is easier overall, that most integration work transfers, or that the proposed schedule is credible. M0 as specified cannot resolve those questions.

Reviewed all four evidence files and spot-checked the K2 implementation. No games or emulators launched.

## Findings

1. **HIGH — §§1–2, 8, 13. Absence of EE overlays is overstated.** One ELF and absent loader strings establish no obvious conventional overlays. They do not exclude relocated raw code, compressed executable payloads or generated code. The 143 syscall instructions remain unanalyzed.
   **Settle with:** loader/syscall cross-references, executable-pointer provenance, archive payload scans and eventually runtime write-to-execute tracing.

2. **HIGH — §§1, 3. Incorrect matching percentage.** `k1-vs-k2.md` §3 reports 35/1,833 large functions (1.9%). The 0.87% figure measures their share of total instructions. “Exact” also means normalized instructions with immediates and call targets discarded.
   **Settle with:** corrected denominators, explicit normalization rules and verification against actual function boundaries.

3. **HIGH — §3. Engine dissimilarity exceeds the evidence.** Cross-compiler matching has unknown sensitivity. Zero shared RTTI identifiers is uninformative when K2 lacks RTTI names. The SDK boundary is explicitly guessed. Shared Legion markers establish little about runtime architecture.
   **Settle with:** independently matched call graphs, object layouts, animation structures, rendering pipelines and known-positive cross-compiler controls.

4. **MEDIUM — §§2–4. VU program similarity is mischaracterized.** The strongest match is 98.6% upper-word sequence similarity but 87.6% full-instruction similarity. Six MPG payloads need not represent six independent programs. The detection heuristic can miss other uploads.
   **Settle with:** reconstruct micro-memory destinations, entry points, lower-word differences and runtime upload/kick coverage.

5. **HIGH — §§4–6. Reuse percentages have no coherent denominator.** Unchanged source, transferable engineering knowledge and avoided effort are different quantities. A largely unchanged renderer can still require extensive integration debugging. The 40% sound-driver estimate is particularly unsupported.
   **Settle with:** separate source reuse, interface compatibility and engineering effort. Replace percentages with tested, untested, adaptation-required and unknown classifications until measured.

6. **HIGH — §§4–5, 9. The pipeline is materially K2-specific.** K2 `tools/run-pipeline.sh` explicitly extracts BNS overlays, constructs a combined ELF, merges overlay-derived resident rows and builds overlay sets. Removing this architecture requires changes across multiple stages.
   **Settle with:** clean K1-only generation, compilation, linking and initialization without K2 inputs, generated files or address assumptions.

7. **HIGH — §§2, 4, 8. Indirect-flow coverage is unquantified.** The 339 switch-like branch sites are not necessarily 339 distinct tables. The comparison identifies 5,374 candidate functions versus the architecture estimate of 3,800. Neither establishes completeness.
   **Settle with:** reconciled function inventory, bounded table recovery, pointer-target coverage, exception-path inspection and explicit unresolved-dispatch diagnostics.

8. **HIGH — §§4, 8. IOP compatibility is assumed at the wrong level.** Executing real IRX still depends on the BIOS-less interpreter’s kernel services, imports, module initialization, scheduling, RPC and interrupt semantics. KESSOUND additionally imports `modmidi`. RPC-to-driver mapping remains guessed.
   **Settle with:** complete import/export ordinal matrix, actual module startup, RPC registration, concurrent streaming/MIDI playback and repeated initialization tests.

9. **HIGH — §§4, 8. Concrete CDVD incompatibility is understated.** The K2 fork’s `CD.cpp:810–813` returns 6 whenever initialized for `sceCdStatus`. This is a verified implementation limitation. Whether K1 depends on changing status remains unknown.
   **Settle with:** K1 status-call cross-references and tests covering completion, seek, streaming, callbacks and simultaneous EE/IOP disc access.

10. **HIGH — §§4–5, 8–9. HLE audit coverage is overstated.** K2 `app/hle_audit.cpp` compares selected guest functions against host implementations using registers and RAM. This does not establish asynchronous device behavior, callback ordering or blocking semantics.
    **Settle with:** binding-by-binding coverage and differential event traces for CDVD, pad, memory cards, MPEG/IPU and SIF.

11. **HIGH — §§2, 8, 11. Timing is an original-speed correctness risk.** Cause 5 is VIF1. Its interrupt delivery, VBlank flag polling, alarms and scheduler progress can block ordinary gameplay before interpolation matters. Fifty-five VBlanks per second can coexist with a frozen guest.
    **Settle with:** reference interrupt ordering, guest progress checkpoints, simulation cadence and DMA/VIF completion traces.

12. **MEDIUM — §§2, 6–8. Media and save requirements are premature.** Six sampled movie headers do not establish all 123 codecs. The absent `\SOUND` paths remain unexplained. A different save format alone does not require rewriting filesystem-level memory-card HLE.
    **Settle with:** whole-disc stream census, decoded audio samples, file-open traces and cross-compatible save/load round trips.

13. **HIGH — §§8, 11. Parity and release criteria omit material risks.** No scenario/branch coverage matrix, deterministic reference inputs, long-session resource limits, save recovery tests or dependency redistribution audit are specified. Screenshots cannot establish simulation parity.
    **Settle with:** predefined campaign coverage, gameplay-state comparisons, repeated transitions, soak tests and a dependency/license inventory.

14. **HIGH — §10, 13. Effort estimates are unsupported.** Calendar dates do not measure engineering hours. Milestone ratios lack baseline weights and cumulative/incremental definitions. The overall 0.7–1.0× estimate cannot be reproduced. Removing overlays saves unknown marginal effort because K2 already solved them.
    **Settle with:** reconstructed K2 work breakdown, comparable scope, person-hours, explicit contingency and updated forecasts from measured K1 spikes.

15. **CRITICAL — §§9, 11, 13. M0 cannot support the proposed commitment decision.** Static analysis cannot produce an execution trace. Choosing the branch threshold after counting weakens the gate. Successful recompilation alone establishes neither executable correctness nor runtime compatibility.
    **Settle with:** preregistered time and cost limits, zero unexplained reachable dropped branches, a linked native executable and separate approved runtime gates through interactive title and representative battle.

## Material opportunities to simplify or de-risk

- **Defer archive decoding.** Expose original ISO sectors/files to guest code and let K1 parse ALLDATA/SDF unless a demonstrated host requirement demands extraction.
- **Minimize HLE initially.** Retain recompiled guest library implementations where practical, especially computational routines. Start with indispensable platform boundaries.
- **Build a headless bring-up target.** Exclude launcher, updater, first-start packaging, interpolation and graphical enhancements from initial feasibility work.
- **Exploit the shared VU candidate.** Compare complete instructions and input packets using K2’s offline replay machinery before assuming interpolation knowledge is unusable.
- **Establish a reference baseline early.** Subject to launch approval, capture boot, movie transition, title, battle and save/load behavior before debugging native divergences.
- **Split the decision.** M0 establishes build feasibility. M1 establishes runtime viability. A representative battle plus save/load establishes whether a full-port estimate is defensible.

**Recommendation — Retain the investigation, withdraw the numerical reuse and schedule conclusions, and postpone full-project authorization until runtime evidence exists.**
