//! Prepare a print-only copy before Typst lays out any placements of this asset.
use super::*;

// PNG alpha is either part of each pixel (types 4 and 6) or specified by
// a tRNS chunk before the first IDAT. Skip payloads, including compressed data.
fn needs_flattening(data: &[u8]) -> bool {
    if !data.starts_with(b"\x89PNG\r\n\x1a\n") {
        return false;
    }
    if matches!(data.get(25), Some(4 | 6)) {
        return true;
    }
    let mut chunks = &data[8..];
    while chunks.len() >= 12 {
        match &chunks[4..8] {
            b"tRNS" => return true,
            b"IDAT" | b"IEND" => return false,
            _ => {}
        }
        let length = u32::from_be_bytes(chunks[..4].try_into().unwrap()) as usize;
        let Some(rest) = chunks.get(12..).and_then(|bytes| bytes.get(length..)) else {
            break;
        };
        chunks = rest;
    }
    false
}

pub(super) fn stage(
    dir: &Path,
    members: &mut Vec<String>,
    name: &str,
    path: &str,
    data: &[u8],
    size: &imagesize::ImageSize,
) -> Result<()> {
    members.push(name.to_owned());
    if !needs_flattening(data) {
        return write(&dir.join(name), data);
    }

    // Only generated names reach the command. Force the PNG decoder and
    // request a single frame, without applying the source's virtual canvas.
    let input = format!("source-{name}");
    members.push(input.clone());
    write(&dir.join(&input), data)?;
    let tool = if std::env::var_os("PATH")
        .is_some_and(|paths| std::env::split_paths(&paths).any(|p| p.join("magick").is_file()))
    {
        "magick"
    } else {
        "convert"
    };
    let result = run(
        dir,
        tool,
        &[
            &format!("png:{input}[0]"),
            "-background",
            "white",
            "-alpha",
            "remove",
            "-alpha",
            "off",
            "-define",
            "png:exclude-chunk=date,time,tRNS",
            "png:-",
        ],
    )
    .map_err(|mut error| {
        if error.code == "E0602" {
            error.message = format!(
                "Install ImageMagick to flatten transparent PNGs for PDF export. {}",
                error.message
            );
        }
        error
    })?;
    if !result.status.success() {
        let log = String::from_utf8_lossy(&result.stderr);
        let reason = log.lines().next().unwrap_or("conversion failed");
        return Err(issue(
            "E0501",
            path,
            format!("ImageMagick could not flatten PNG onto white: {reason}"),
        ));
    }
    let flat = result.stdout;
    if !flat.starts_with(b"\x89PNG\r\n\x1a\n")
        || needs_flattening(&flat)
        || !imagesize::blob_size(&flat)
            .is_ok_and(|s| s.width == size.width && s.height == size.height)
    {
        return Err(issue(
            "E0502",
            path,
            "expected an opaque PNG at the original dimensions",
        ));
    }
    write(&dir.join(name), &flat)
}
