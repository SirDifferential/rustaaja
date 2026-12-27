# PR-05 — Optional local inference feasibility

**Requires** PR-04. Read the [optional feature boundary](../../PROOFREADING.md#optional-advanced-proofreading) and [resource policy](../../PROOFREADING.md#resource-and-recovery-policy).

- [ ] Propose one explicit CMake opt-in, off by default, mapped to a non-default Cargo feature. Cover direct Cargo builds, GUI builds, combined build and test scripts, packages and capability detection. Exclude inference code, dependencies, tests and UI from ordinary builds. Keep the existing default commands usable unchanged.
- [ ] Prototype a supervised local llama.cpp child process using configurable machine-local executable and GGUF paths. No bundled model, downloads, cloud fallback or shared service requirement. Use a fake worker for deterministic integration tests.
- [ ] Trial one loaded model, one request at a time, fresh contexts, constrained JSON and bounded output. Begin with a 2,048-token total context. Compare smaller batches, CPU operation and GPU offload on available hardware. Record runtime and model versions, quantization, startup, throughput, RAM and peak VRAM.
- [ ] Evaluate the [17 checks](../../PROOFREADING.md#check-catalogue) on authorized examples, clean controls and unseen passages. Measure per-check precision, recall and false positives. Compare one sweep with an independent repeat. Estimate overnight duration from measured throughput.
- [ ] Present a recommendation for runtime versions, model requirements, budgets, configuration, CLI flags, report format, cancellation, exit codes and GUI compatibility. Record untested hardware explicitly. Obtain approval for public contracts before PR-06.

## Acceptance

- [ ] Demonstrate default CLI, GUI, tests and packaging without any inference software, model, GPU or inference-specific dependency. Check the dependency graph and package contents.
- [ ] Demonstrate the enabled build can edit, validate, export and run ordinary tests without an installed model or runtime. Only an explicit proofread attempt should report missing inference components.
