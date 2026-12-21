# Novel compiler

`novel` turns plain-text scenes into EPUB 3, editable ODT and paperback PDF books.

## Build and run on Linux

You need Rust and Cargo 1.85 or later, a C linker and GNU libunistring (`libunistring.so.5`).

```sh
cargo build --release --locked
./target/release/novel --project examples/wanderers-journal-2 stats
```

[Documentation](docs/README.md) · [Install export tools](docs/EXPORT_DEPENDENCIES.md) · [Example novel](examples/wanderers-journal-2/README.md)
