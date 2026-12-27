# PR-04 — Live spelling acceptance

**Requires** PR-03. This completes the independent spelling feature.

- [ ] Compare baseline and enabled builds on the same hardware. Measure median and p95 input-to-paint latency, highlight delay, cold dictionary load, memory and cache growth. Exercise sustained typing, large pastes, scrolling and rapid scene changes in a representative 15,000-word scene.
- [ ] Test slow lookups, worker failure, rapid dictionary changes, Unicode and repeated invalid words. Verify the editor never waits for a lookup and ordinary typing does not rescan the whole book. Investigate noticeable regressions before acceptance.
- [ ] Run GUI tests offscreen and under headless Wayland. Check all themes and document real desktop or IME checks still needed.
- [ ] Verify bundled or system dictionary discovery in a clean Linux installation. Compare builds of the same book with and without learned words and verify no spelling diagnostics enter compiler output.
- [ ] Publish user instructions, dependency notices and a test report. Record measured performance and remaining limitations.
