<img src="gui/rustaaja.png" alt="" width="64" align="left">

# Rustaaja
## My novel writing software

<img src="docs/preview1.png" alt="" width="800" align="left">

This is a software for writing novels. Note that this entire project **was written by LLMs**, so if you don't like AI code, this software isn't for you.

This README is written by a human, as I don't think LLMs write good human-readable documentation.

## Background

As of 2026, I've written a bit shy of 10 novels, all with Scrivener. While Scrivener is a fine piece of software, it falls short on just about everything it does, mainly because it *is* a WYSIYWYG editor and uses RTF as its data format. Secondly, Scrivener's developers have stated on their forums that Scrivener is not a formatting engine, or a print layouting tool, but an idea brainstorming software with a virtual corkboard. I got Scrivener *because* it exports to print, epub, and other formats.

Even though I've worked in Scrivener as though it used plaintext data in the scene files, I still occasionally get odd export bugs that I hear from my readers. One example: In the epub version of [I Shouldn't Have Robbed A God](https://jessekaukonen.net/books/wanderers-journal/i-shouldnt-have-robbed-a-god/), the font size randomly changed between chapters 1-2, then again between 3-4. I for sure did not change the font in the RTF file where I pay great attention to never applying custom styling like this unless it uses a well-defined styling format.

It turns out that Scrivener ran into a rare bug that happens if:

- There is a chapter end
- Followed by a scene file with nothing but an image
- Followed by a scene break symbol
- Followed by a chapter heading
- Followed by an epigraph style section
- Followed by prose

For some reason, this changed the font size in the epub export, but not in the others. Since Scrivener is a closed source product, that's where I ran into a wall and finally decided to just "write" my own software instead of spending an unreasonable time ensuring all my possible output formats avoid this bug for all my books that I publish.

Since LLMs are now here to stay, whatever you think about them, it made no sense for me to stop writing novels for a 3 months to write this software when I could just take 2 days to spec out 20 000 words of specs and have an LLM write it for me in 4 days.

## The design

These are main design principles I used for Rustaaja.

#### This is *NOT* a WYSIWYG editor

All the novel's data is plaintext UTF8 with no visual formatting (italics, bold, font changes, margins...). Formatting is delegated to build time, by using a custom bbcode variant that allows placing inline & block formatting into the scenes. The human writing the book does not see how ie. `[emphasis]` looks until the book is exported.

This is the main pain point I've had with all writing software so far. Most novelists are not technical people, and they don't think like an engineer. They might work in a rich text file (ie. Word) and manually insert indents, font changes, page breaks, without considering that the page size they are working with does not match the possible paperback & hardcover paper sizes, and that EPUB might not support manual page control like this. They might not think that an EPUB will not respect those font changes as users can override them. What if, later, they decide to change every place in the book where they manually adjusted font to 14, but now want that to be 16?

Without using some styling system, all this now requires manual work, which is slow but also error prone. Yes, Word supports styles and everyone should use them, but Word is still not designed for writing novels that are exported to many possible formats without at least a few things breaking. Yes, I've tried.

Rustaaja works by having "export presets" which include formatting rules for each of the possible outputs. As EPUB, print, and a LibreOffice ODT will have different requirements, it makes no sense for the writer to think about what a font looks like until the book is exported.

The scientists working in academia might now ask: Why not Latex, which is the standard in academic journals? Latex is, unfortunately, cumbersome, and there are no good Latex templates for exporting a fiction novel. This means I would have to write my own formatters for print, epub, ODT and so on, and this would quickly lead to feature creep that Latex isn't designed for.

#### GUI tool on top of plaintext data

<img src="docs/preview3.png" alt="" width="800" align="left">

Rustaaja is made out of two components: the CLI tool for building & validating data, and a GUI component for actual writing. The GUI component hides the formatting tags such as `[emphasis]` by default and simply displays a background color for a block that has a formatting applied to it. This way, as you write an epigraph block or a line to be formatted as a thought, you see a color in the paragraph signifying that a formatting will be added here on export. The GUI tool also features a preview mode which makes **educated guess** as to what the formatting **might** look in some exported format, but critically this is not a true view into what your print books will *exactly* end up as.

The GUI tool is largely inspired by Scrivener, but simplified so it does away with the features I always considered a distraction from what was important. I don't need Scrivener's corkboard or spitballing features, as I have a file system for that. I don't need a way to design characters using character sheets, when I can just have a file on disk for the same. By cutting all this, the GUI focuses only on being a good writing tool.

The GUI tool communicates with the CLI tool using [NDJSON](https://github.com/ndjson/ndjson-spec). Critically, if you don't like the GUI tool I "wrote", there is nothing stopping you from working with the plaintext data manually in Vim, VSCode, or whatever plaintext editing tool you want. All you need to do is make sure what you write validates correctly.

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

#### Git friendly

As all data is plaintext, it works nicely with git. The tooling has no built in git functionality, as I believe everyone should execute their git commands manually to ensure everything in the git repo is managed 100% by a human.

## Building

### Linux

To build and use this software, you'll need these dependencies (Debian 13 as an example):

CLI tool:

```
sudo apt install build-essential binutils rustc cargo libunistring5 coreutils
```

GUI tool:

```
sudo apt install cmake ninja-build qt6-base-dev qt6-wayland libtomlplusplus-dev libunistring-dev pkg-config libhunspell-dev hunspell-en-us
```

On a Debian machine running the packaged GUI, install `libhunspell-1.7-0` and `hunspell-en-us` alongside the other desktop runtime dependencies. The GUI uses the system dictionary in `/usr/share/hunspell`. See [Spelling](gui/README.md#spelling) to change dictionaries or manage project words. CLI-only builds and exports need neither package.

Export requirements:

```
sudo apt install ca-certificates curl tar xz-utils qpdf poppler-utils imagemagick \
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

Build

```
# Cleans previous build artifacts, skip if not needed.
rm -rf -- target/build

# Compiles the CLI + GUI tool and makes a deployable .tar.gz package
./build.sh

# You can also run the GUI binary directly and open the example project
./target/build/package/rustaaja/start examples/wanderers-journal-2/
```

Compile all three formats of the "I Shouldn't Have Robbed a God" which is included as a sample project:

```bash
./target/build/package/rustaaja/bin/rustaaja-cli --project examples/wanderers-journal-2 build all
```

This should write `paperback.pdf`, `epub.epub` and `odt.odt` under `examples/wanderers-journal-2/build/`.

For doing a fast proofread pass, do:

```
rustaaja-cli --project examples/wanderers-journal-2 proofread --deterministic
```

There's also an experimental local LLM mode which can be built with:

```
./build.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON`
```

### Windows

I don't have Windows, so if you need a Windows build, please contribute.

### Mac

I don't have a Mac, so if you need a Mac build, please contribute.

## Usage

The simplest way to make a novel with Rustaaja is to use the GUI tool that automates all the busywork. If you want to do things manually, or want to understand how the data looks, this section is for you. Make sure to look at the [example projects](/examples/) while reading.

The central building block in a novel are these files:

* [book.toml](/examples/wanderers-journal-2/book.toml), which is a minimal file for the high level details. You rarely need to work with this file once it exists.
* [markup.toml](/examples/wanderers-journal-2/markup.toml), which defines what custom styles exist in the novel, but does not specify what they are yet.
* Export profiles, which contain the sausage making of exporting to every possible format. This is what defines what the book actually ends up looking like.
    * [epub.toml](/examples/wanderers-journal-2/export-profiles/epub.toml)
    * [odt.toml](/examples/wanderers-journal-2/export-profiles/odt.toml)
    * [paperback.toml](/examples/wanderers-journal-2/export-profiles/paperback.toml)
* [structure.toml](/examples/wanderers-journal-2/structure.toml), which specifies the novel's tree structure.

The book's structure works with a reasonably minimal syntax:

```
[[parts]]
directory = "synopsis"
title = "Synopsis"

[[parts.chapters]]
directory = "to-rob-a-god"
title = "To Rob a God"
scenes = ["recap.txt"]

[[parts]]
directory = "part-one"
title = "Part One"
  
[[parts.chapters]]
directory = "chapter-01"
scenes = [
  { file = "scene-01.txt", separator_after = "none" },
  "scene-02.txt",
]

[[parts.chapters]]
directory = "chapter-02"
scenes = [
  "scene-01.txt",
  "scene-02.txt",
]

[[parts.chapters]]
directory = "chapter-03"
scenes = [
  { file = "scene-01.txt", separator_after = "none" },
  "scene-02.txt",
  "scene-03.txt",
  "scene-04.txt",
]
```

While I designed this so it *can* be written by hand, it's intended to be used by a tool.

Let's look at some of the scene files:

[part-one/chapter-06/scene-01.txt](/examples/wanderers-journal-2/manuscript/part-one/chapter-06/scene-01.txt) is a scene containing only a single image.

<img src="docs/preview2.png" alt="" width="800" align="left">

```
[image src="assets/images/plate-04.jpg" layout="fullpage" alt="The Undercity revealed" crop="center" /]
```

In the exported book, this will result in either a full page image that extends into the page's bleed area, or an image centered on the page for EPUB. It makes little sense to me to mix a full page image with a scene's prose, as structurally it's better to separate the two for easier exporting.

[chapter-06/scene-03.txt](/examples/wanderers-journal-2/manuscript/part-one/chapter-06/scene-03.txt) is a bread & butter chapter with no bells or whistles.

```
[epigraph]
Where do wish spirits come from? Unspoken wishes, of course.

The Wanderer’s Journal, Pool Chamber, 4th Bestiary
[/epigraph]

Hours later, Nerguiin returned to the vault of engraved, cubical columns holding the domed ceiling in place and found Silt asleep on her side. She considered waking her, but instead just sat down to rest and inspected the single, head-sized mushroom she had picked up on her way back.

Nerguiin counted the icicles in the ceiling, rolling the mushroom in her hands. The hunger and thirst made her dizzy, but somehow the cold no longer bothered her as much. It was as though a part of the campfire had joined her for the journey back, perhaps not to become hers, but at least to keep her company.
```

This shows how custom formatting is added to the text in the plaintext data, and how normal prose flows. The important engineering decision here is that paragraphs are broken by two newlines. The exception for this is custom block formatting for ie. poetry which can override this, but there must be a valid block style applied for the CLI tool to not complain about this during validation.

And here's some LLM written documentation:

* [Markup language details](/architecture/cli/MARKUP_LANGUAGE.md)
* [GUI hotkeys](/docs/hotkeys.md)
* [Using Rustaaja](/docs/using-rustaaja.md)

## Agentic usage

I run my own agents in a [sandboxed Docker container](https://github.com/sirDifferential/codex-sandbox) which, among other tools, installs Rustaaja CLI by default. You'll want to add [project-AGENTS.md](docs/project-AGENTS.md) into your project dir's `AGENTS.md`.

The Docker container also comes with couple of [Rustaaja skills](https://github.com/SirDifferential/codex-sandbox/tree/main/skills), including a non-tool based [Scrivener import](https://github.com/SirDifferential/codex-sandbox/blob/main/skills/scrivener-to-rustaaja/SKILL.md). Do note that the Scrivener skill allows the agent to interpret your data to a degree, so if you don't want agents *ever* touching your manuscript for even an import to rid RTF tags, don't use the Scrivener import.

## Proofreading with LLMs

There are two ways to do proofreading: Local models (offline, no data sent to the cloud) and online (data is sent to cloud).

## Local LLM

* Make sure you have [GPU-enabled llama.cpp](https://github.com/ggml-org/llama.cpp) available
* Run [`./download-models.sh`](download-models.sh) to fetch some 100 GB of model data into `models/` directory.
* Run a proofread on a specific chapter:

```
  ./target/build/package/rustaaja/bin/rustaaja-cli \
    --project examples/wanderers-journal-2 proofread \
    --chapter manuscript/part-one/chapter-08 \
    --model "$PWD/models/gemma-4-31B-it-Q4_K_M.gguf"
```

* To do an "overnight" proofread pass with local models: 

```sh
./target/build/package/rustaaja/bin/rustaaja-cli \
  --project examples/wanderers-journal-2 proofread --overnight \
  --model "$PWD/models/gemma-4-31B-it-Q4_K_M.gguf"
```

The overnight scan takes about 7-8 hours for a 120k novel on my 32GB RAM + NVIDIA GeForce RTX 3070 (8GB VRAM) rig. It produces about 50% false positives, which I consider a low amount.

## Online LLM

* Note that this sends your data to OpenAI and costs tokens
* Have Codex CLI available + sign in it
* Run a proofread:

```
rustaaja-cli --project examples/wanderers-journal-2 proofread --codex --active-only --overnight --max-requests 300
```

* As of January 2027, the cheapest subscription tier runs out of tokens around halfway through proofreading a 120k novel. If run is interrupted due to running out of tokens, you can resume it like so:

```
rustaaja-cli --project examples/wanderers-journal-2 proofread --codex --active-only --overnight --resume 1798798769326509558-18 --max-requests 150
```

where the resume id is the proofreading run in `.local/state/rustaaja/proofreading`
