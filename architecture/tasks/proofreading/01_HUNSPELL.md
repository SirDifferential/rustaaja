# PR-01 — Hunspell and dictionary discovery

**Requires** none. Read the [live spelling design](../../PROOFREADING.md#two-independent-tools).

- [x] Integrate the Hunspell library into the Qt GUI. Expose a narrow word lookup operation. Never request suggestions or launch a process per word.
- [x] Supply a usable US English default. Verify redistribution rights, attribution and notices for the library and dictionary. Document the required system dictionary package if bundling is unsuitable.
- [x] Enumerate installed dictionaries and support a manually selected matching `.aff` and `.dic` pair. Handle encodings explicitly. Keep machine-specific paths outside the book.
- [x] Update CMake, Linux dependency instructions, sandbox build instructions and deployment checks. Keep CLI-only builds independent of Hunspell.

## Acceptance

- [x] Test known words and misspellings, dictionary switching, missing or mismatched files and unsupported encodings. Never report every word as misspelled when initialization fails.
- [x] Verify a clean Linux install finds English without manual configuration. Confirm no inference tooling is required.

## Implementation record

The GUI uses the [Hunspell 1.7 C API](https://github.com/hunspell/hunspell/blob/v1.7.2/src/hunspell/hunspell.h) for a single lookup per word. One worker will own the handle in PR-02. An unavailable dictionary returns no verdict. Switching invalidates the old handle even if the new pair fails. The loader accepts UTF-8 only, checks both files before handing them to the library and keeps paths in memory. The options dialog belongs to PR-03.

Search XDG data roots in order under `hunspell`, `myspell/dicts` and `myspell`. Use the first matching `en_US` pair. Require the system packages to keep the library replaceable and leave the [SCOWL dictionary notices](https://metadata.ftp-master.debian.org/changelogs/main/s/scowl/scowl_2020.12.07-4_copyright) with the distributed data. The Rustaaja archive includes neither. No CLI, inference or manuscript changes.

### Verification

- Ubuntu 24.04, GCC 13.2, Qt 6.4.2, CMake 3.28.3 and system Hunspell 1.7.2. The initial sandbox lacked development headers and the English dictionary. For local testing only, temporary declarations for the four C functions and pkg-config metadata under `target/pr01/runtime` linked the installed shared library. No downloaded packages.
- `cmake -S gui -B target/pr01/gui -G Ninja -DCMAKE_BUILD_TYPE=Release` and `cmake --build target/pr01/gui -j3` passed with those temporary files. Offscreen CTest passed all ten existing suites with the existing debug CLI. Only the system English test failed due to missing data. Discovery, dictionary switching and invalid input tests passed. A separate run with a small synthetic XDG dictionary passed all cases.
- `cmake/test-bundle.sh` passed against a manually staged archive with this GUI and the existing CLI. Clang-format 18, shell syntax, Git whitespace checks and `cargo fmt --all -- --check` passed. Offline Cargo tests stopped at missing `toml_writer`, so Clippy and a fresh combined build remain unverified. No export changes.
- After the sandbox rebuild, `cmake -S gui -B target/pr02 -G Ninja -DCMAKE_BUILD_TYPE=Release` and `cmake --build target/pr02 -j3 --target dictionary-test` used the installed Hunspell 1.7.2 headers, pkg-config metadata and US English dictionary without overrides. All six Qt Test results passed, including default English discovery and lookup. No model or inference runtime is used by this build.
