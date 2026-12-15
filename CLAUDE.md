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
  datetime.*     dates, durations, VTIMEZONE evaluation, RRULE in words and
                 its expansion (ExpandRRule), vCalendar 1.0 rule conversion;
                 Environment = platform hooks
  vcard.* icalendar.*  format models built from the component tree
  mime.*         e-mail (.eml): headers, MIME walk, calendar/contact parts
  document.*     entry point: bytes (or an e-mail) -> Document -> RenderHtml / RenderText
  view.*         presentation model shared by both renderers
src/plugin/    the Windows Lister plugin: exports (TCCalCardView.cpp),
               WebView2 host (webview.cpp), Windows Environment + INI (winutil.cpp)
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

## Windows build

`build.cmd` (MSVC, both bitnesses, runs ctest, packages `dist\*.zip`). The
WebView2 SDK comes from NuGet at configure time, pinned by SHA-256 in
`src/CMakeLists.txt`; `WebView2LoaderStatic.lib` is MSVC-only, so other
toolchains link `WebView2Loader.dll.lib` (development only). On Linux the
plugin can be compile- and link-checked with llvm-mingw
(`~/agent-workspace/toolchains/llvm-mingw-*`) through CMake with a Windows
toolchain file; MinGW lacks `EventToken.h` (a one-line stub defining
`EventRegistrationToken` is enough). Wine does not run on this VM.

## Rules worth keeping

- **WebView2 stays offline** (the user's requirement): the environment is
  created with `--host-resolver-rules="MAP * ~NOTFOUND"` and a dead
  `--proxy-server`, background networking off, SmartScreen
  (`IsReputationCheckingRequired`), extensions, SSO and crash upload off.
  The page is served from memory under `https://tccalcardview.invalid/`;
  everything else gets 403. Never add anything that fetches.
- **WebView2's browser starts from the system folder** (`EnterLaunchDirectory`
  in `webview.cpp`), not from TC's current folder, which is the viewed
  file's folder and may be a NAS share or a long path. Keep any new
  environment creation inside that bracket.
- Total Commander passes long paths **without** `\\?\`; every file API call
  goes through `ExtendedLengthPath` (`winutil.cpp`), which also handles UNC.
- Use newer WebView2 interfaces only through QueryInterface, so old runtimes
  keep working (`TargetCompatibleBrowserVersion` is the first GA, 86).
- Lister constants: `lcp_fitlargeronly` = 32, `lcp_center` = 64,
  `lcp_darkmode` = 128 (checked against Double Commander's wlxplugin.pas;
  TCOfficeView's listplug.h has the first two wrong).
- The name is TCCalCardView ("TCPimView" was dropped: it reads as "TCP").
- **Untrusted input, in TC's process.** Every limit lives in `ParseOptions`
  (depth, property count, warnings). Never add recursion over input depth
  or a quadratic loop over input size. Recurrence expansion is bounded
  separately, by a day budget per rule and per document (`view.cpp`).
- **The page is static.** No script, no external resource: the HTML carries
  a CSP (`default-src 'none'; img-src data:; style-src 'unsafe-inline'`),
  links are emitted only for `http(s)`, `mailto`, `tel` and `#fragments`
  (`IsSafeHref`), pictures only after their bytes sniff as an image.
  Both renderers strip bidi embedding/override/isolate controls from their
  output (`StripBidiControls`), so no text can disguise itself. Thumbnails
  are decoded only by WIC's built-in decoder for the sniffed format.
- **Every example parses without warnings** (`test_examples.cpp`). A new
  example that is *meant* to be broken belongs in a unit test instead.
- **Examples use fictional data only**: RFC 2606 domains (`example.com`,
  `.org`, `.net`), phone numbers reserved for fiction (`+1 202 555 01xx`,
  UK Ofcom drama ranges `+44 20 7946 0xxx`, `+44 7700 900xxx`), invented
  names and places. Photos come from `src/tools/make_example_images.py`.
- Example files keep their exact bytes (`.gitattributes` marks them
  `-text`); several are deliberately CRLF, windows-1250 or UTF-16.
