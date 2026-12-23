<img src="gui/rustaaja.png" alt="" width="64" align="left">

# Rustaaja

Write novels in the Rustaaja desktop editor or any text editor. The bundled `rustaaja-cli` turns plain-text scenes into EPUB 3, editable ODT and paperback PDF books.

[Release notes](RELEASE_NOTES.md) · [Documentation](docs/README.md) · [Desktop guide](gui/README.md) · [Example novel](examples/wanderers-journal-2/README.md) · [Export dependencies](#export-dependencies)

## Build and run on Linux

For the desktop app and CLI, use Rust and Cargo 1.85+, C++20, CMake 3.22+, Ninja, Qt 6.4+, toml++ 3.4+ and GNU libunistring. On Debian 13, install the build dependencies once.

```bash
sudo apt update
sudo apt install build-essential rustc cargo coreutils cmake ninja-build \
  qt6-base-dev qt6-wayland libtomlplusplus-dev libunistring-dev
```

From the repository root, **`./build.sh` builds both programs and creates the Linux package**. CMake reports which export tools are available. You can write and edit without installing them.

```bash
./build.sh
./target/build/package/rustaaja/start
```

Pass a project folder to `start` to open it directly. To deploy on another compatible Linux machine, extract `target/build/rustaaja-linux-<architecture>.tar.gz` and run `./rustaaja/start` from the extraction directory. The launcher selects the bundled CLI even if a different compiler is configured. Keep the directory together.

The archive uses the host’s Qt 6 Widgets, Network and Concurrent libraries, desktop platform plugin, toml++ 3, libunistring 5 and standard C/C++ runtime. The destination needs its own [export tools](#export-dependencies).

### Reset the build

Run these commands from the repository root. Save any package you want to keep outside `target/build` first.

```bash
rm -rf -- target/build
./build.sh
```

This clears CMake’s cache, generated build files, Ninja state, Qt-generated sources, object files, the combined build’s Cargo output and packaged binaries. For the [standalone GUI build](gui/README.md#build-and-run), remove `target/gui` instead. A normal `cmake --build target/build --target clean` retains CMake’s configuration. Avoid `cargo clean` for a targeted reset because the workspace shares the top-level `target/` directory.

### CLI only

The CLI needs Rust and Cargo 1.85+, a C linker, GNU libunistring (`libunistring.so.5`) and Linux `/proc/self/fd`. On Debian 13, install `build-essential rustc cargo libunistring5 coreutils`.

From the repository root, build the CLI and try it on the example novel. This works before installing any export tools.

```bash
cargo build --release --locked
./target/release/rustaaja-cli --project examples/wanderers-journal-2 stats
```

To run `rustaaja-cli` from any directory, install the binary for your user account. Add the PATH line to `~/.profile` for future sessions.

```bash
install -Dm755 target/release/rustaaja-cli "$HOME/.local/bin/rustaaja-cli"
export PATH="$HOME/.local/bin:$PATH"
rustaaja-cli --version
```

You can also build and install in one step with `cargo install --locked --path cli --root "$HOME/.local"`. Add `--offline` to either Cargo command if the locked dependencies are cached.

## Export dependencies

For `rustaaja-cli build all`, install the [Debian packages](#debian-packages-for-all-formats), [Typst](#typst-for-print), [EPUBCheck](#epubcheck-for-epub) and [ODT schemas](#odt-schemas). The commands target **Debian 13 on x86-64** and use tool versions tested on Ubuntu 24.04 x86-64. Other architectures need a matching Typst archive and checksum.

| Build | Required tools and files |
| --- | --- |
| All formats | GNU `sha256sum` from `coreutils` |
| [Paperback PDF](architecture/cli/PDF_EXPORT.md) | Typst ≥ 0.15.1, [qpdf](https://packages.debian.org/trixie/qpdf) ≥ 11.9.0, [Poppler](https://packages.debian.org/trixie/poppler-utils) ≥ 24.02.0 (`pdfinfo`, `pdffonts`, `pdfimages`, `pdftotext`), project fonts and an ISBN-13 |
| [EPUB](architecture/cli/EPUB_EXPORT.md) | Info-ZIP `zip` and `unzip`, [Java](https://packages.debian.org/trixie/openjdk-21-jre-headless) (tested with OpenJDK 21), EPUBCheck ≥ 5.2.1 |
| [Editable ODT](architecture/cli/ODT_EXPORT.md) | Info-ZIP `zip` and `unzip`, `xmllint` from `libxml2-utils`, ODF 1.3 document and manifest schemas |

The compiler checks minimum tool versions and validates each output. Debian 13’s qpdf 12.2.0 satisfies the version check. Use the same tool versions and fonts across machines when comparing pagination or file hashes.

### Debian packages for all formats

```bash
sudo apt install ca-certificates curl tar xz-utils qpdf poppler-utils \
  zip unzip openjdk-21-jre-headless libxml2-utils
```

Set the schema directory in the same shell and add the export to `~/.profile` for future sessions. Use an absolute path. If unset, the compiler looks in `/opt/odf-1.3`.

```bash
export ODF_SCHEMA_DIR="$HOME/.local/share/odf-1.3"
```

The downloads below use temporary directories and verify the exact archives or files before installation. If a checksum fails, stop and check the download and version. Once installed, the exporters run offline.

### Typst for print

Download the [Typst 0.15.1 Linux x86-64 archive](https://github.com/typst/typst/releases/download/v0.15.1/typst-x86_64-unknown-linux-musl.tar.xz) from the [official GitHub release](https://github.com/typst/typst/releases/tag/v0.15.1). These commands download it, extract the executable and install it manually in `~/.local/bin`.

```bash
(
  set -eu
  test "$(uname -m)" = x86_64
  tmp=$(mktemp -d)
  trap 'rm -rf -- "$tmp"' EXIT
  cd "$tmp"
  curl -fL --retry 3 -o typst.tar.xz \
    https://github.com/typst/typst/releases/download/v0.15.1/typst-x86_64-unknown-linux-musl.tar.xz
  echo 'a6d077d0a95eed5a2eba715b2dae06be954f624ccbf85758a03f389ded33118c  typst.tar.xz' | sha256sum -c -
  tar -xJf typst.tar.xz
  install -Dm755 typst-x86_64-unknown-linux-musl/typst "$HOME/.local/bin/typst"
)
```

The CLI supplies the print template. It reads font files from the project, even when the same fonts are installed system-wide. A new book needs licensed faces and an ISBN in [the paperback profile](cli/src/project/templates/paperback.toml). The illustrated example already includes its own EB Garamond files and a synthetic ISBN.

### EPUBCheck for EPUB

Install the [complete EPUBCheck 5.2.1 ZIP](https://github.com/w3c/epubcheck/releases/download/v5.2.1/epubcheck-5.2.1.zip) from the [W3C release](https://github.com/w3c/epubcheck/releases/tag/v5.2.1). Keep the JAR alongside its library directory. The CLI invokes `epubcheck` by name, so install a launcher that forwards every argument to Java.

```bash
(
  set -eu
  tmp=$(mktemp -d)
  trap 'rm -rf -- "$tmp"' EXIT
  cd "$tmp"
  curl -fL --retry 3 -o epubcheck.zip \
    https://github.com/w3c/epubcheck/releases/download/v5.2.1/epubcheck-5.2.1.zip
  echo '0532f6291faa2bb729dd253f958868a2a57dbd2c32f881a97c7c980c5940309e  epubcheck.zip' | sha256sum -c -
  mkdir -p "$HOME/.local/share"
  unzip -qo epubcheck.zip -d "$HOME/.local/share"
  cat > epubcheck <<'LAUNCHER'
#!/bin/sh
exec java -jar "$HOME/.local/share/epubcheck-5.2.1/epubcheck.jar" "$@"
LAUNCHER
  install -Dm755 epubcheck "$HOME/.local/bin/epubcheck"
)
```

### ODT schemas

The ODT exporter uses `xmllint` for offline validation. Install both [OASIS OpenDocument 1.3 Relax NG schemas](https://docs.oasis-open.org/office/OpenDocument/v1.3/os/schemas/) under the filenames the CLI expects.

```bash
(
  set -eu
  tmp=$(mktemp -d)
  trap 'rm -rf -- "$tmp"' EXIT
  cd "$tmp"
  base=https://docs.oasis-open.org/office/OpenDocument/v1.3/os/schemas
  curl -fL --retry 3 -o document.rng "$base/OpenDocument-v1.3-schema.rng"
  curl -fL --retry 3 -o manifest.rng "$base/OpenDocument-v1.3-manifest-schema.rng"
  echo '40bad03efdbb02825230d357da0aa6ac679934c5bf56c6281752c0c24d58e4e6  document.rng' | sha256sum -c -
  echo '8aee71f03484be112af972d622cc9031280c007b0a454ae8815e8e333c9bdd17  manifest.rng' | sha256sum -c -
  install -Dm644 document.rng "$ODF_SCHEMA_DIR/document.rng"
  install -Dm644 manifest.rng "$ODF_SCHEMA_DIR/manifest.rng"
)
```

LibreOffice Writer is optional for generating ODT files. Install it to edit the result and refresh the contents index. The [full test suite](architecture/verification.md) also uses `python3-uno`. For the example’s layout in Writer, install the bundled [regular](examples/wanderers-journal-2/assets/fonts/EBGaramond.ttf) and [italic](examples/wanderers-journal-2/assets/fonts/EBGaramond-Italic.ttf) EB Garamond fonts on the reading machine.

## Verify the installation

Run the checks in the same shell you will use for builds. If you have multiple copies of a tool, use `command -v typst` or `command -v epubcheck` to check which executable is selected.

```bash
typst --version
qpdf --version
pdfinfo -v
pdffonts -v
pdfimages -v
pdftotext -v
java -version
epubcheck --version
xmllint --nonet --noout "$ODF_SCHEMA_DIR/document.rng" "$ODF_SCHEMA_DIR/manifest.rng"
```

From the repository root, build all three formats of the illustrated example.

```bash
./target/build/package/rustaaja/bin/rustaaja-cli --project examples/wanderers-journal-2 build all
```

The example writes `paperback.pdf`, `epub.epub` and `odt.odt` under `examples/wanderers-journal-2/build/`. Expect six `W0504` warnings for compact illustrations and one `W0503` for the ODT font. Leave off `--strict` for this demonstration. For a production print run, use an assigned ISBN, restore the 300 ppi minimum and supply high-resolution grayscale artwork.

## Versioning

Rustaaja releases must follow [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html). The GUI and CLI share one [release version](architecture/README.md#release-versioning).

## License

Rustaaja and its documentation are available under the [MIT License](LICENSE). See the [third-party notices](THIRD_PARTY_NOTICES.txt) for dependency licenses.

The [Wanderer’s Journal 2 example novel and artwork](examples/wanderers-journal-2/README.md#attribution-and-license) are licensed under CC BY 4.0. The bundled [EB Garamond](examples/wanderers-journal-2/assets/fonts/OFL.txt) and [DejaVu](examples/example-novel/assets/fonts/LICENSE.txt) fonts retain their own licenses.
