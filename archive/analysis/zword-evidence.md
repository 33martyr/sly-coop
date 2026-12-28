# Zword 0.2.6 – local static analysis of Bandwidth of Thieves

Date: 27 December 2026. Scope: understand the game functionality and evaluate a reverse-engineering tool for independent C++ reimplementation. No original mod binary was executed, no debugger attached, and the sample was not uploaded. No proprietary pseudocode, raw code listings, protocol, keys, or game assets are in this report.

## Verified portable Windows tool

- Source: [sai2fast/zword](https://github.com/sai2fast/zword) ([v0.2.6 release](https://github.com/sai2fast/zword/releases/tag/v0.2.6), published by `github-actions[bot]` on 26 December).
- Archive: `zword-v0.2.6-x86_64-pc-windows-msvc.zip` (42,584,790 bytes).
- SHA-256: `11d001626cc3f854c68bd082ad0c03f449cac486297d8983b14fd0026402f613`. Independently read the digest from the [GitHub release API](https://api.github.com/repos/sai2fast/zword/releases/tags/v0.2.6), verified the release's `SHA256SUMS` manifest against its own API digest, then checked that the archive matched **both**. Archive paths were validated before extraction. Integrity and source-of-download verified; not a separate cryptographic source-to-binary attestation. The annotated tag and commit are marked unsigned by GitHub.
- Executed verified tool only: `zword --version` reports 0.2.6, commit `9c99967111a8`, Windows x64; API resolves the tag to full commit `9c99967111a889da95b594ac0f092c4118b0bfb3`.
- Portable local installation in a dedicated temporary directory, no global PATH, IDE registration, MCP setup or modifications to the game. Zword's per-analysis store is deliberately isolated from the open-source mod repository and not included with it.

## Comparable sample and timings

Sample: `sly2coop.dll` extracted locally from the user-provided original mod package. 1,302,528 bytes, PE x86-64, SHA-256 `fcfec037d12fc5fcf4b5e3833b50137e6491d5208fa7b268f0144be274612bc8` (same hash as the REA benchmark). Measurements on the user's Windows PC. One initial run, ordinary Windows process wall time; includes CLI startup. No controlled CPU load or warm/cold repetitions; not a formal head-to-head benchmark.

| Operation | Measured wall time | Result |
|---|---:|---|
| Fresh CLI `inspect` | 0.063 s | File/image metadata |
| Fresh store `sweep-prepare` | 0.399 s | 982 discovered candidates |
| `sweep-run --all --workers 1` | 3.061 s | 982 published, 701 complete, 281 partial, no failed/unsupported/pending |
| Exact string reference query, `FCollectPickup` | 0.204 s | No results; index explicitly partial |
| Exact string reference query, `SetPickupState` | 0.079 s | One string and one referencing function |
| Exact string reference query, `RestartJobAtCheckpoint` | 0.085 s | One string and one referencing function |
| Targeted decompilation of common referencing function (first page only; no text exported) | 0.603 s | Reported complete; 10,229-byte declared function |

The whole-image sweep ended with **partial** discovery and 24,185 unexplored bytes in 1,367 ranges, despite finishing its discovered candidate list. A completed command does not mean complete binary coverage. A successful single-function result also does not prove a semantic reconstruction. Independent fresh-store single-invocation checks (no prior sweep): FCollectPickup 0.470 s; SetPickupState 0.475 s; RestartJobAtCheckpoint 0.467 s. Results were identical, so these observed queries can run without preparing a full decompilation sweep. (Fresh store, not cold OS disk cache.) Three exact function-name lookups returned zero matches: names seen in string data do not establish that the corresponding routines are defined in this DLL. Raw ASCII byte search corroborated that `FCollectPickup` and `CollectPickup` are absent in this exact sample. That does not rule out equivalent collection behaviour, a different DLL, or computed references.

Reproduce locally with the verified CLI and fresh explicit `--store` directory. Run `inspect <sample>`, `sweep-prepare <sample> --store <private_store>`, then `sweep-run <binary_id> <sweep_id> --all --workers 1 --time-budget 45 --store <private_store>`. For individual requests use `find-string <sample> <name> --exact --detail full --max-references 16 --no-debug-info --store <private_store> --budget-ms 30000`. Results from these commands must be checked for status, not merely exit code.

The remaining three locally extracted DLLs also opened successfully with the static metadata command: SDL2.dll (278,016 bytes, 82 ms), sly2link.dll (794,624 bytes, 32 ms), slyeos_transport.dll (2,335,744 bytes, 33 ms), each PE x86-64. The same three gameplay strings, as well as EnablePo, BroadcastTaskEvent, SetDamageState, and SetPoCurrent, returned no exact string matches in sly2link.dll (partial index). This prioritizes sly2coop.dll for the current gameplay questions; it does not classify the full link layer or transport. No proprietary transport, entitlement or authentication analysis was performed.

## Functional evidence relevant to our independent design

**Observed:** Specific engine names are present in byte-backed strings. Zword recognizes a common referencing function from unwind-table evidence and direct calls. For the agreed test:

| Target text | String reference evidence |
|---|---|
| `SetPickupState` | One reference in the common declared function, with a matching direct code-site indication |
| `RestartJobAtCheckpoint` | One reference in the same function |
| `FCollectPickup` | No textual hit in this sample |

The same referencing function also refers to the engine concepts for enabling and choosing a player, broadcasting task events, damage/reaction state, removing world objects and looking them up by existing OID. Another distinct function includes a textual diagnostic about player enabling and fade.

**Interpretation:** These facts are consistent with an architecture that first binds engine lifecycle and object APIs, then changes their native state during play, rather than only painting HUD markers. They are **not** evidence of the original mod's packets, exact hook arrangement, per-player ownership or gameplay algorithms. Our independent implementation should continue to validate expected native behavior against the authorized public SafeHouse source and our own tests. The next stages remain authoritative player controls, actual actor animation/character ownership, safe damage/revive and task lifecycle, and stable authored-object pickup sync. The original source adapter for shared clue bottles and the independent mission/player-control modules are better implementation inputs than inferred proprietary pseudocode.

## Recommendation

Use Zword now for fast, evidence-oriented triage of the relevant DLLs and targeted native cross-reference questions. Its portable CLI, local store, byte-backed results, and explicit partial-status warnings help shorten the research loop. Keep Ghidra + REA available to independently validate the incomplete portions, recover difficult C++ control flow and data/type relationships, and compare the tool's candidate coverage. The tool authors publish speed and accuracy comparisons in the [official methodology and benchmark material](https://github.com/sai2fast/zword#benchmarks); those are vendor-reported tests, not established on this local mod. Neither tool is proven generally more accurate based on this single workload.

## REA/Ghidra independent cross-check on the same DLL

Later local REA 7.2.0/Ghidra 12.2 measurements were reported by a separate static-analysis run (see [rea-evidence.md](rea-evidence.md)). Opening the same SHA-256 sample took 2.053 s, and the first cold overview 130.206 s, including the Java bridge and lazy analysis startup. The warm searches took approximately 55 ms, 40 ms and 75 ms for the three names respectively as reported. Both tools agreed on the two exact code references found and the absence of the requested FCollectPickup text. These are different workflows and initial-analysis boundaries; the measurements do not establish which decompiler is generally more accurate.