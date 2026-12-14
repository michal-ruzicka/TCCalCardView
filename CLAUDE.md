# TCCalCardView — project notes for Claude

## What this is

A Total Commander **Lister plugin** (`.wlx` / `.wlx64`) that renders
iCalendar, vCalendar 1.0 and vCard 2.1/3.0/4.0 files as a readable page.
Unlike its sibling TCOfficeView (which hosts Windows preview handlers), it
**parses the files itself**: the parsers and renderers are the product.

## Layout

```
src/core/      portable C++17 core: no Win32, no third-party code
  text.*         charsets (UTF-8/16, windows-125x, ISO-8859-x), QP, base64
  contentline.*  RFC 5545 / 6350 content lines, folding, params, BEGIN/END tree
  datetime.*     dates, durations, VTIMEZONE evaluation, RRULE in words,
                 vCalendar 1.0 rule conversion; Environment = platform hooks
  vcard.* icalendar.*  format models built from the component tree
  document.*     entry point: bytes -> Document -> RenderHtml / RenderText
  view.*         presentation model shared by both renderers
src/tests/     own minimal test harness (check.h), unit tests, example tests,
               libFuzzer target fuzz_document.cpp
src/tools/     calcardrender (CLI renderer), generator scripts
examples/      sample files, one folder per format (test input too)
```

## Build and test on Linux (core only)

```
cmake -S src -B build/linux -DCMAKE_CXX_COMPILER=clang++ -DTCCV_SANITIZE=ON
cmake --build build/linux -j && ./build/linux/calcardtests
./build/linux/calcardrender --text --utc-offset +0100 examples/vcard/02-vcard-3.0.vcf
```

Fuzz after any parser change (clang only):
`cmake -S src -B build/fuzz -DCMAKE_CXX_COMPILER=clang++ -DTCCV_FUZZ=ON`,
then run `build/fuzz/fuzz_document` on a corpus copied from `examples/`.

## Rules worth keeping

- **Untrusted input, in TC's process.** Every limit lives in `ParseOptions`
  (depth, property count, warnings). Never add recursion over input depth
  or a quadratic loop over input size.
- **The page is static.** No script, no external resource: the HTML carries
  a CSP (`default-src 'none'; img-src data:; style-src 'unsafe-inline'`),
  links are emitted only for `http(s)`, `mailto`, `tel` and `#fragments`
  (`IsSafeHref`), pictures only after their bytes sniff as an image.
- **Every example parses without warnings** (`test_examples.cpp`). A new
  example that is *meant* to be broken belongs in a unit test instead.
- **Examples use fictional data only**: RFC 2606 domains (`example.com`,
  `.org`, `.net`), phone numbers reserved for fiction (`+1 202 555 01xx`,
  UK Ofcom drama ranges `+44 20 7946 0xxx`, `+44 7700 900xxx`), invented
  names and places. Photos come from `src/tools/make_example_images.py`.
- Example files keep their exact bytes (`.gitattributes` marks them
  `-text`); several are deliberately CRLF, windows-1250 or UTF-16.
