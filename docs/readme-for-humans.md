# Rustaaja
## My novel writing software

This is a software for writing novels. Note that this entire project **was written by LLMs**, so if you don't like AI code, this software isn't for you.

This README is written by a human, as I don't think LLMs write good human-readable documentation.

## Background

As of 2026, I've written a bit shy of 10 novels, all with Scrivener. While Scrivener is a fine piece of software, it falls short on just about everything it does, mainly because it *is* is a WYSIYWYG editor and uses RTF as its data format. Secondly, Scrivener's developers have stated on their forums that Scrivener is not a formatting engine, or a print layouting tool, but an idea brainstorming software with a virtual corkboard. I got Scrivener *because* it exports to print, epub, and other formats.

Even though I've worked in Scrivener as though it used plaintext data in the scene files, I still occasionally get odd export bugs that I hear from my readers. One example: In the epub version of [I Shouldn't Have Robbed A God](https://jessekaukonen.net/books/wanderers-journal/i-shouldnt-have-robbed-a-god/), the font size randomly changed between chapters 1-2, then again between 3-4. I for sure did not change the font in the RTF file where I pay great attention to never applying custom styling like this unless it uses a well-defined styling format.

It turns out that Scrivener ran into a rare bug that happens if:

- There is a chapter end
- Followed by a scene file with nothing but an image
- Followed by a scene break symbol
- Followed by a chapter heading
- Followed by an epigraph style section
- Followed by prose

For some reason, this changed the font size in the epub export, but not in the others. Since Scrivener is a closed source product, that's where I ran into a wall and finally decided to just "write" my own software instead of spending an unreasonable time ensuring all my possible output formats avoid this bug for all my books that I publish.

Since LLMs are now here to stay, whatever you think about them, it made no sense for me to stop writing novels for a 3 months to write this software when I could just spend 2 days to write 20 000 words of specs and have an LLM write it for me in 4 days.

## The design

These are main design principles I used for Rustaaja.

#### This is *NOT* a WYSIWYG editor

All the novel's data is plaintext UTF8 with no visual formatting (italics, bold, font changes, margins...). Formatting is delegated to build time, by using a custom bbcode variant that allows placing inline & block formatting into the scenes. The human writing the book does not see how ie. `[emphasis]` looks like until the book is exported.

This is the main pain point I've had with all writing software so far. Most novelists are not technical people, and they don't think like an engineer. They might work in a rich text file (ie. Word) and manually inserts indents, font changes, page breaks, without considering that the page size they are working with does not match the possible paperback & hardcover paper sizes they might have, and that EPUB might not support page changes. They might not think that an EPUB will not respect those font changes as users can override them. What if, later, they decide to change every place in the book where they manually adjusted font to 14, but now want that to be 16?

Without using some styling system, all this now requires manual work, which is slow but also error prone. Yes, Word supports styles and everyone should use them, but Word is still not designed for writing novels that are exported to many possible formats without at least a few things breaking. Yes, I've tried.

Rustaaja works by having "export presets" which include formating rules for each of the possible formats. As EPUB, print, and a LibreOffice ODT will have different requirements, it makes no sense for the writer to think about what a font looks like until the book is exported.

The scientists working in academia might now ask: Why not Latex, which is the standard in academic journals? Latex is, unfortunately, cumbersome, and there are no good Latex templates for exporting a fiction novel. This means I would have to write write my own formatters for print, epub, ODT and so on, and this would quickly lead to feature creep that Latex isn't designed for.

#### GUI tool on top of plaintext data

Rustaaja is made out of two components: the CLI tool for building & validating data, and a GUI component for actual writing. The GUI component hides the formatting tags such as `[emphasis]` by default and simply displays a background color for a block that has a formatting applied to it. This way, as you write an epigraph block or a line to be formatted as a thought, you see a color in the paragraph signifying that a formatting will be added here on export. The GUI tool also features a preview mode which makes **educated guess** as to what the formatting **might** look in some exported format, but critically this is not what your print books will end up looking.

The GUI tool is largely inspired by Scrivener, but simplified so it does away with the features I always considered a distraction from what was important. I don't need Scrivener's corkboard or spitballing features, as I have a file system for that. I don't need a way to design characters using character sheets, when I can just have a file on disk for the same. By cutting all this, the GUI focuses only on being a good writing tool.

The GUI tool communicates with the CLI tool using [NDJSON](https://github.com/ndjson/ndjson-spec). Critically, if you don't like the GUI tool I "wrote", there is nothing stoping you from working with the plaintext data manually in Vim, VSCode, or whatever plaintext editing tool you want. All you need to do is make sure what you write validates correctly.

#### Tree structure

Scrivener's best feature is easily its tree structure for working with a manuscript. I've copied that system, so with Rustaaja a book looks like this:

```
- Manuscript
  - Book part 1
    - IntroChapter
        - cool-scene.txt
        - another-cool-scene.txt
    - AnotherChapter
        - illustration.txt
        - map.txt
        - warm-scene.txt
    - Interlude
        - first-interlude.txt
        - second-interlude.txt
  - Book part 2
      - ChillyChapter
        - chilly-scene.txt
```

This allows a smooth implementation for:

- Automatic scene breaks between scenes.
- Table of contents generation.
- Dragging & dropping chapters and scenes around.
- Visually seeing the placement of scenes and chapters.
- Exporting a novel to various output formats

## Building

### Linux

To build and use this software, you'll need these dependencies (Debian 13 as an example):

CLI tool:

```
sudo apt install build-essential rustc cargo libunistring5 coreutils
```

GUI tool:

```
TBD
```

Export requirements:

```
sudo apt install ca-certificates curl tar xz-utils qpdf poppler-utils \
  zip unzip openjdk-21-jre-headless libxml2-utils libreoffice
```

Also install these manually:

* Download [Typst](https://github.com/typst/typst/releases/tag/v0.15.1) and install like so:

```
  tar -xJf typst.tar.xz
  install -Dm755 typst-x86_64-unknown-linux-musl/typst "$HOME/.local/bin/typst"
```

* Download [EPUBCheck](https://github.com/w3c/epubcheck/releases/download/v5.2.1/epubcheck-5.2.1.zip) and install like so:

```
  unzip -qo epubcheck.zip -d "$HOME/.local/share"
  # The CLI invokes `epubcheck` by name, so install a launcher that forwards every argument to Java.
  cat > epubcheck <<'LAUNCHER'
#!/bin/sh
exec java -jar "$HOME/.local/share/epubcheck-5.2.1/epubcheck.jar" "$@"
LAUNCHER
  install -Dm755 epubcheck "$HOME/.local/bin/epubcheck"
```

* Download `OpenDocument-v1.3-schema.rng` and `OpenDocument-v1.3-manifest-schema.rng` from [OASIS OpenDocument 1.3 Relax NG schemas](https://docs.oasis-open.org/office/OpenDocument/v1.3/os/schemas/) like so:

```
  # Adapt as needed
  echo 'export ODF_SCHEMA_DIR="$HOME/.local/share/odf-1.3"' >> $HOME/.bashrc && source $HOME/.bashrc
  wget https://docs.oasis-open.org/office/OpenDocument/v1.3/os/schemas/OpenDocument-v1.3-schema.rng -O document.rng
  wget https://docs.oasis-open.org/office/OpenDocument/v1.3/os/schemas/OpenDocument-v1.3-manifest-schema.rng -O manifest.rng
  install -Dm644 document.rng "$ODF_SCHEMA_DIR/document.rng"
  install -Dm644 manifest.rng "$ODF_SCHEMA_DIR/manifest.rng"
```

Run the following checks:

```
typst --version
qpdf --version
pdfinfo -v
pdffonts -v
pdfimages -v
pdftotext -v
java -version
epubcheck --version

# Prints nothing if all good
xmllint --nonet --noout "$ODF_SCHEMA_DIR/document.rng" "$ODF_SCHEMA_DIR/manifest.rng"
```

Build & install

```
cargo build
TBD: Install
```

Build all three formats of the "I Shouldn't Have Robbed a God" which is included as a sample project:

```bash
rustaaja-cli --project examples/wanderers-journal-2 build all
```

This should write `paperback.pdf`, `epub.epub` and `odt.odt` under `examples/wanderers-journal-2/build/`.

### Windows

I don't have Windows, so if you need a Windows build, please contribute.

### Mac

I don't have a Mac, so if you need a Windows build, please contribute.
