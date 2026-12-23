use super::{
    Dir, Inventory, Result, Structure, issue,
    profile::{Profile, Registry, SeparatorKind, Target, Whitespace, valid_slug},
};
use crate::{Diagnostic, SCHEMA_VERSION, SourceSpan};
use serde::{Deserialize, de::DeserializeOwned};
use std::{
    collections::BTreeMap,
    io::{BufReader, Read, Seek},
    path::Path,
};

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
struct Metadata {
    schema_version: i64,
    book: Book,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Book {
    pub title: String,
    pub author: String,
    pub language: String,
    #[serde(default)]
    pub subtitle: String,
    #[serde(default)]
    pub publisher: String,
    #[serde(default)]
    pub edition: String,
    #[serde(default)]
    pub copyright: String,
    pub publication_date: Option<toml::value::Datetime>,
}

fn decode<T: DeserializeOwned>(dir: &Dir, path: &str) -> Result<T> {
    let source = dir.text(path)?;
    let value = toml::from_str(&source).map_err(|error: toml::de::Error| {
        let mut d = issue("E0101", path, error.message());
        if let Some(range) = error.span() {
            let position = |index: usize| {
                let prefix = source.get(..index)?;
                Some((
                    prefix.bytes().filter(|b| *b == b'\n').count() + 1,
                    prefix.rsplit('\n').next()?.chars().count() + 1,
                ))
            };
            if let (Some((start_line, start_column)), Some((end_line, end_column))) =
                (position(range.start), position(range.end))
            {
                d.span = Some(SourceSpan {
                    start_byte: range.start,
                    end_byte: range.end,
                    start_line,
                    start_column,
                    end_line,
                    end_column,
                });
            }
        }
        d
    })?;
    // Serde also accepts positional arrays for structs. In schema 1 only
    // manifest lists are arrays, and no list can contain a nested array.
    let doc: toml::Table =
        toml::from_str(&source).map_err(|e: toml::de::Error| issue("E0101", path, e.message()))?;
    check_arrays(path, &doc)?;
    Ok(value)
}

fn check_arrays(path: &str, table: &toml::Table) -> Result<()> {
    for (key, value) in table {
        match value {
            toml::Value::Table(child) => check_arrays(path, child)?,
            toml::Value::Array(items) => {
                if path != "structure.toml"
                    || !matches!(key.as_str(), "parts" | "chapters" | "backmatter" | "scenes")
                {
                    return Err(issue("E0101", path, format!("unexpected array for {key}")));
                }
                for item in items {
                    if let Some(child) = item.as_table() {
                        check_arrays(path, child)?;
                    } else if key != "scenes" || !item.is_str() {
                        return Err(issue("E0101", path, format!("expected table in {key}")));
                    }
                }
            }
            _ => {}
        }
    }
    Ok(())
}

pub struct Project {
    pub(crate) root: Dir,
    pub book: Book,
    pub structure: Structure,
    pub registry: Registry,
}

impl Project {
    pub fn load(start: &Path) -> Result<Self> {
        let root = Dir::discover(start)?;
        let Metadata {
            schema_version,
            book,
        } = decode(&root, "book.toml")?;
        if schema_version != i64::from(SCHEMA_VERSION) {
            return Err(issue("E0102", "book.toml", "expected schema_version = 1"));
        }
        if book.title.trim().is_empty() || book.author.trim().is_empty() {
            return Err(issue(
                "E0101",
                "book.toml",
                "title and author must be nonempty",
            ));
        }
        if !language_tags::LanguageTag::parse(&book.language).is_ok_and(|tag| tag.is_valid()) {
            return Err(issue(
                "E0101",
                "book.toml",
                "expected a valid BCP 47 language tag",
            ));
        }
        if book
            .publication_date
            .is_some_and(|dt| dt.date.is_none() || dt.time.is_some() || dt.offset.is_some())
        {
            return Err(issue(
                "E0101",
                "book.toml",
                "publication_date must be a local date",
            ));
        }
        let structure = decode(&root, "structure.toml")?;
        let mut registry: Registry = decode(&root, "markup.toml")?;
        registry
            .validate()
            .map_err(|msg| issue("E0101", "markup.toml", msg))?;
        for tag in registry.tags.values_mut() {
            tag.whitespace.get_or_insert(Whitespace::Collapse);
        }
        Ok(Self {
            root,
            book,
            structure,
            registry,
        })
    }

    pub fn inventory(&self, validate: bool) -> Result<Inventory> {
        self.structure.inspect_root(&self.root, validate.into())
    }

    pub fn profile_names(&self) -> Result<Vec<String>> {
        let mut names = vec![];
        for (file, kind) in self.root.folder("export-profiles")?.entries()? {
            if !kind.is_dir() && !kind.is_file() {
                return Err(issue(
                    "E0106",
                    &format!("export-profiles/{file}"),
                    "expected ordinary files and directories",
                ));
            }
            if kind.is_file() {
                if let Some(name) = file.strip_suffix(".toml") {
                    names.push(name.to_owned());
                }
            }
        }
        Ok(names)
    }

    pub fn profile(&self, name: &str) -> Result<Profile> {
        if !valid_slug(name) {
            return Err(issue(
                "E0103",
                "export-profiles",
                "invalid export profile name",
            ));
        }
        let path = format!("export-profiles/{name}.toml");
        let mut p: Profile = decode(&self.root, &path)?;
        p.resolve(&self.registry)
            .map_err(|msg| issue("E0302", &path, msg))?;
        Ok(p)
    }

    /// Check only the requested profiles. An unfinished paperback does not block EPUB.
    pub fn checked_profile(
        &self,
        inventory: &Inventory,
        manuscript: Option<&super::Manuscript>,
        name: &str,
    ) -> std::result::Result<(Profile, Vec<Diagnostic>), Vec<Diagnostic>> {
        let p = self.profile(name).map_err(|d| vec![*d])?;
        let path = format!("export-profiles/{name}.toml");
        let mut errors = vec![];
        if let Some(book) = manuscript {
            for tag in &book.used_tags {
                if !p.styles.contains_key(tag) {
                    errors.push(*issue(
                        "E0301",
                        &path,
                        format!("missing [styles.{tag}] for active tag"),
                    ));
                }
            }
        }
        for (flag, enabled) in [
            ("smart_quotes", p.typography.smart_quotes),
            ("smart_apostrophes", p.typography.smart_apostrophes),
        ] {
            if enabled == Some(true) {
                errors.push(*issue(
                    "E0306",
                    &path,
                    format!("typography.{flag} unavailable, use literal Unicode punctuation"),
                ));
            }
        }
        if p.target == Target::Pdf && p.publication.isbn.is_none() {
            errors.push(*issue(
                "E0304",
                &path,
                "paperback validation requires an ISBN-13",
            ));
        }
        if (inventory.needs_separator_image || p.scene_separator.kind == Some(SeparatorKind::Image))
            && p.scene_separator.image.is_none()
        {
            errors.push(*issue(
                "E0303",
                &path,
                "image separator requires scene_separator.image",
            ));
        }
        for img in [
            p.scene_separator.image.as_ref(),
            p.cover.as_ref().and_then(|c| c.image.as_ref()),
        ]
        .into_iter()
        .flatten()
        {
            if let Err(d) = self.image_size(img) {
                errors.push(*d);
            }
        }
        let mut replacements = BTreeMap::new();
        for (src, replacement) in &p.image_overrides {
            // Active originals were checked during parsing. Also validate unused keys.
            if !manuscript.is_some_and(|book| book.images.contains(src)) {
                if let Err(d) = self.image_size(src) {
                    errors.push(*d);
                }
            }
            if !replacements.contains_key(replacement.as_str()) {
                match self.image_size(replacement) {
                    Ok(size) => {
                        replacements.insert(replacement.as_str(), size);
                    }
                    Err(mut d) => {
                        d.message = format!("override for {src} in {path}: {}", d.message);
                        errors.push(*d);
                    }
                }
            }
        }
        let mut buffers = BTreeMap::new();
        for f in p.fonts.values() {
            for (file, bold, italic) in [
                (Some(&f.file), false, false),
                (f.bold_file.as_ref(), true, false),
                (f.italic_file.as_ref(), false, true),
                (f.bold_italic_file.as_ref(), true, true),
            ] {
                if let Some(file) = file {
                    match self.font(file, bold, italic) {
                        Ok(data) if p.target == Target::Pdf => {
                            buffers.insert(file.as_str(), data);
                        }
                        Ok(_) => {}
                        Err(d) => errors.push(*d),
                    }
                }
            }
        }
        let mut warnings = Vec::new();
        if let Some(book) = manuscript.filter(|_| p.target == Target::Pdf && errors.is_empty()) {
            errors.extend(crate::compiler::print_content(
                &buffers,
                &replacements,
                book,
                &p,
                &path,
                &mut warnings,
            ));
        }
        if errors.is_empty() {
            Ok((p, warnings))
        } else {
            errors.extend(warnings);
            Err(errors)
        }
    }

    fn open_asset(&self, path: &str, prefix: &str) -> Result<std::fs::File> {
        if !path.starts_with(prefix) {
            return Err(issue(
                "E0106",
                path,
                format!("asset must be under {prefix}"),
            ));
        }
        self.root.open(path).map_err(|mut d| {
            if d.code == "E0103" {
                d.code = "E0303";
            }
            d
        })
    }

    fn font(&self, path: &str, bold: bool, italic: bool) -> Result<Vec<u8>> {
        let mut file = self.open_asset(path, "assets/fonts/")?;
        let invalid = |msg: &str| issue("E0303", path, msg);
        let mut data = Vec::new();
        file.read_to_end(&mut data)
            .map_err(|e| issue("E0601", path, e.to_string()))?;
        if data.starts_with(b"ttcf") {
            return Err(invalid("expected a single font face"));
        }
        let font =
            ttf_parser::Face::parse(&data, 0).map_err(|_| invalid("expected a TTF or OTF font"))?;
        // A declared variable face can serve both roles when its actual
        // weight axis covers the requested instance.
        let weight = if bold { 700. } else { 400. };
        let matches_weight = font
            .variation_axes()
            .into_iter()
            .find(|axis| axis.tag == ttf_parser::Tag::from_bytes(b"wght"))
            .map_or(font.is_bold() == bold, |axis| {
                axis.min_value <= weight && weight <= axis.max_value
            });
        if !matches_weight || (font.is_italic() || font.is_oblique()) != italic {
            return Err(invalid(
                "font face does not match the declared weight or style",
            ));
        }
        Ok(data)
    }

    pub(super) fn image_size(&self, path: &str) -> Result<imagesize::ImageSize> {
        let invalid = |msg: &str| issue("E0303", path, msg);
        let mut reader = BufReader::new(self.open_asset(path, "assets/images/")?);
        if !matches!(
            imagesize::reader_type(&mut reader),
            Ok(imagesize::ImageType::Png | imagesize::ImageType::Jpeg)
        ) {
            return Err(invalid("expected a PNG or JPEG image"));
        }
        reader
            .rewind()
            .map_err(|e| issue("E0601", path, e.to_string()))?;
        imagesize::reader_size(reader)
            .ok()
            .filter(|s| s.width > 0 && s.height > 0)
            .ok_or_else(|| invalid("invalid image dimensions"))
    }
}
