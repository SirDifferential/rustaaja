# Task 09b — Author decisions for the example

Follow [09a](09a_PUBLIC_EXAMPLE.md). The licensed public example lives in [examples/wanderers-journal-2](../examples/wanderers-journal-2/README.md).

## Resolved

- The author confirmed corporate ownership and CC BY 4.0 licensing of the images, including the cover, artwork, maps and score pages. Include them in the example and preserve the book’s credits.
- Keep the compact images for the demo. Avoid upscaling. The seven score pages may be flattened on white. All pixels were already opaque and lossless grayscale re-encoding preserved their values.
- Fill the print page proportionally, cropping overflow. Keep the entire image visible on a dedicated page in the reflowable EPUB. The current example uses center crops.
- The author approved a configurable PDF image minimum. The example uses 100 ppi. The default remains 300 ppi and strict mode blocks publication on warnings.
- The author requested the dominant front matter and chapter spacing from the hand-fixed print document in PDF and ODT. The [opening review](../docs/implementation/09a-example.md#page-opening-review) records the measurements.

## Open

1. **ISBN.** Keep the clearly labeled synthetic identifier for testing, or supply an assigned ISBN for this edition?
2. **Presentation.** Review the synopsis heading pair, chapters 1 and 6 opening art, the closing epigraph, Bloopers and Appendix. Check the edges of the cropped maps, particularly the outer ring on physical page 71. Confirm whether the illustrated demo is acceptable for Task 09.

Record answers in the milestone report. Keep source bundles and intermediate working files out of version control. No external publication or release is authorized by this review task.
