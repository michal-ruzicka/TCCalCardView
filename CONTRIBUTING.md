# For Contributors

**This document is for developers who want to build, modify or extend the plugin.**

The project lives at <https://github.com/michal-ruzicka/TCCalCardView>. Bug
reports and patches are welcome via the project's
[issue tracker](https://github.com/michal-ruzicka/TCCalCardView/issues) and
[pull requests](https://github.com/michal-ruzicka/TCCalCardView/pulls).

## Prerequisites

- [**Visual Studio 2026 Build Tools**](https://visualstudio.microsoft.com/)
  with the components listed in [`.vsconfig`](.vsconfig): the MSVC toolset,
  the Windows SDK and CMake. For a build that matches the CI build byte for
  byte, use the pinned release, 18.13.0 (see
  [Reproducible Builds](#reproducible-builds)). Installing with
  `vs_buildtools.exe --config .vsconfig` (as
  `setup-build-environment-example.cmd` and the CI workflow do) selects
  exactly those. The full Visual Studio IDE works too, but is not required.

No .NET SDK, no extra runtime: the project is C++17 / Win32 / COM, linked
against the static MSVC runtime. The one third-party input is the
[WebView2 SDK](https://www.nuget.org/packages/Microsoft.Web.WebView2)
(headers and the static loader library), which CMake downloads from NuGet
at configure time and checks against the SHA-256 pinned in
`src\CMakeLists.txt`. It is only needed to build: the loader is linked into
the plugin, and at run time the plugin uses the WebView2 Runtime that
Windows provides.

The portable core (parsers and renderers) also builds on Linux or macOS with
clang or gcc, which is the quickest way to work on it; see
[The portable core](#the-portable-core).

## Repo Layout

| Path | Description |
|---|---|
| `.github/` | GitHub Actions CI workflow (`workflows/build.yml`), Dependabot configuration |
| `build\` | CMake out-of-source build trees (gitignored) |
| `dist\` | Released ZIP bundles (gitignored) |
| `docs\` | Screenshots in the README, light and dark (regenerate with `src/tools/make_screenshots.sh`) |
| `examples\` | Sample files of every supported format and feature, all fictional; also test input (see [`examples/README.md`](examples/README.md)); shipped in the ZIP |
| `src\core\` | The portable core: content-line parser, charsets, dates and time zones, the vCard and calendar models, the view model and the HTML and text renderers. Standard C++17 only |
| `src\plugin\` | The Windows Lister plugin: exports, WebView2 host, Windows time zones and settings |
| `src\tests\` | Unit tests with a small harness of the project's own, example tests, the libFuzzer target |
| `src\tools\` | `calcardrender` (renders a file as the plugin does, on any OS) and the generators of committed data (charset tables, example pictures) |
| `src\pluginst.inf`, `src\TCCalCardView.sample.ini` | Total Commander's install metadata and the sample settings, both shipped in the ZIP |
| `.gitattributes` | Line-ending rules; keeps the example files' bytes exactly as committed |
| `.vsconfig` | Visual Studio component selection; pins the MSVC toolset and Windows SDK versions for the CI workflow and `setup-build-environment-example.cmd` |
| `build.cmd` | Top-level build driver: builds and tests both bitnesses, packages the ZIP |
| `build-fingerprint.ps1` | Describes one build for comparing two of them (see [When the hashes differ](#when-the-hashes-differ)); called by `build.cmd` |
| `CHANGELOG.md` | Release notes in Keep a Changelog format; bundled in every release ZIP |
| `CLAUDE.md` | Project notes for Claude Code; bundled in every release ZIP |
| `CONTRIBUTING.md` | Developer documentation (this file); bundled in every release ZIP |
| `LICENSE.md` | Apache License 2.0; bundled in every release ZIP |
| `README.md` | End-user documentation; bundled in every release ZIP |
| `setup-build-environment-example.cmd` | One-shot script: downloads sources from GitHub, installs Visual Studio Build Tools, and runs `build.cmd`; designed for VMs and Windows Sandbox |

## Build

From any command prompt where `vswhere.exe` can be found:

```cmd
build.cmd
```

The script locates Visual Studio Build Tools via `vswhere` and activates the
compiler environment itself — no Developer Command Prompt is needed. It drives
CMake (NMake Makefiles generator) for both bitnesses (x86 and x64) using the
sources under `src\`, runs the tests of each bitness (`ctest`: the unit
tests and every file under `examples\`), and packages the artifacts, the Markdown documents and the `examples\`
folder into `dist\TCCalCardView.v<version>.zip` — the same auto-install
bundle described in *Installation*. The version is read from `src\pluginst.inf` as the single
source of truth; CMake generates the `version.h` behind the version
resource of the DLL from it.

To set up a build environment from scratch on a fresh Windows installation
(VM, [Windows Sandbox](https://learn.microsoft.com/windows/security/application-security/application-isolation/windows-sandbox/),
or similar), `setup-build-environment-example.cmd` in the repo root downloads 
the sources, installs the required toolchain, and runs `build.cmd` 
automatically. Open it in a text editor before running — it is intentionally 
readable so you can see and trust every step.

The same `build.cmd` is what the GitHub Actions CI workflow runs on every
push and pull request. The workflow uploads the resulting ZIP as a
downloadable artifact but does **not** publish GitHub Releases — that step
is done locally after GPG-signing the artifact (see *Release process*
below).

All actions in the workflow are pinned to a full commit SHA (required by
the repository's *Require actions to be pinned to a full-length commit SHA*
policy). Dependabot is configured to open monthly PRs that bump those SHAs
when upstream actions release new versions — do not update the SHAs by
hand.

### Reproducible Builds

Every build from the same source commit produces byte-identical binaries,
regardless of when or where the build runs. Users can therefore independently
verify that a published ZIP was built from the published source code without
having to trust the build infrastructure.

#### What makes the build deterministic

Four independent sources of non-determinism are eliminated:

| Source | Mechanism |
|---|---|
| PE `TimeDateStamp` field in `.dll` / `.exe` | Linker flag `/BREPRO` zeros it |
| Non-deterministic hash in MSVC `.obj` files | Compiler flags `/Brepro /experimental:deterministic` |
| Absolute source paths in debug info | Compiler flag `/pathmap:<src-dir>=./` strips the machine-local prefix |
| File modification times in ZIP entries | Normalized to `release-date=` read from `src\pluginst.inf` |

Four additional parameters are pinned so that "same source" also means "same
compiler output":

| Parameter | Pinned to | Files that must match |
|---|---|---|
| Visual Studio release | `18.13.0` | `build.cmd` (`EXPECTED_VS`), `.github\workflows\build.yml` (`VS_BUILDTOOLS_VERSION`, `_URL`, `_SHA256`), `setup-build-environment-example.cmd` (`VS_BUILDTOOLS_URL`, `_SHA256`) |
| Exact `cl.exe` version | `19.51.36263` | `build.cmd` (`EXPECTED_CL`) |
| MSVC toolset (major.minor) | `14.51` | `build.cmd` (`CMAKE_T`), `.vsconfig` (also used by the CI workflow) |
| Windows SDK | `10.0.26100.0` | `build.cmd` (`CMAKE_SDK`), `.vsconfig` (also used by the CI workflow) |
| WebView2 SDK | `1.0.4370.26` | `src\CMakeLists.txt` (`TCCV_WEBVIEW2_VERSION`, `TCCV_WEBVIEW2_SHA256`) |

The Visual Studio release matters on its own: an update can service the
toolset libraries (`libcmt.lib`, `libcpmt.lib`, `libvcruntime.lib`) and the
Windows SDK (`libucrt.lib`, headers) without changing the `cl.exe` version or
the folder names. The CI workflow therefore installs Build Tools with the
fixed-version bootstrapper of the pinned release (its SHA-256 is checked),
not the latest one. Locally, keep Visual Studio at that release, or install
the pinned Build Tools next to it with the same bootstrapper and point
`build.cmd` at them:

```
set TCCV_VSINSTALL=C:\BuildTools
build.cmd
```

Without `TCCV_VSINSTALL`, `build.cmd` uses the newest Visual Studio that
`vswhere` reports. It warns when its version (`VSCMD_VER`, shown in the
Developer Command Prompt banner) is not `EXPECTED_VS`.

`build.cmd` checks `cl.exe` against `EXPECTED_CL` and prints a warning if
they differ — the build continues regardless. The check exists so that when
a local and a CI build produce different hashes, the first thing to look at
in both logs is the `cl.exe` version line. Two builds from the same toolset
major.minor but different `cl.exe` patch versions will produce different
binaries; this happens when VS patches land at different times on local
machines and CI runner images. Update `EXPECTED_CL` (with a matching VS
update on both sides) when you want to re-establish bit-for-bit parity.

The toolset is selected by passing `-vcvars_ver=%CMAKE_T%` to `VsDevCmd.bat`
before invoking CMake. The SDK is enforced by CMake:

```
cmake ... -DCMAKE_SYSTEM_VERSION=10.0.26100.0
```

If the SDK is missing, CMake fails with a descriptive error rather than
silently falling back to a different version.

#### Verifying a build

The independent reference point is the SHA-256 of the ZIP itself, not files
inside it — `sha256sums.sha256` is bundled inside the same archive, so it is only
as trustworthy as the ZIP it came from.

To verify a release:

1. Run `build.cmd` locally on the release commit. The script prints the SHA-256
   of the produced ZIP at the end of its output.
2. Compare that hash against the SHA-256 printed in the *Build (x86 + x64)*
   step of the [GitHub Actions run](https://github.com/michal-ruzicka/TCCalCardView/actions)
   for the same commit.
3. Optionally, compare against the published release ZIP's SHA-256:
   ```
   certutil -hashfile dist\TCCalCardView.vX.Y.Z.zip SHA256
   ```

If all three match, the released ZIP is identical to what the source builds.

`sha256sums.sha256` inside the ZIP is useful as a convenience check after
extraction — to confirm that an individual file was not corrupted during
download or extraction — but it is not an independent trust anchor.

#### When the hashes differ

After each bitness, `build.cmd` runs `build-fingerprint.ps1`, which writes
`build\fingerprint-x64.txt` and `build\fingerprint-x86.txt` and prints them
into the log; the CI workflow also uploads them as the
`TCCalCardView-fingerprints` artifact. A fingerprint lists everything that
decides the bytes of the plugin DLL, with machine-specific folders replaced by
placeholders (`<VS>`, `<VCTools>`, `<WindowsSdkDir>`, `<src>`, `<build>`), so
two builds of the same commit should have identical fingerprints apart from
the lines marked *informational*. Compare a local one with the one from CI:

```
fc build\fingerprint-x64.txt %USERPROFILE%\Downloads\TCCalCardView-fingerprints\fingerprint-x64.txt
```

Read the differences from the top; the first section that differs is usually
the cause:

| Section | What a difference means |
|---|---|
| `[toolchain]` | Another Visual Studio, MSVC toolset or Windows SDK build. The same version number with another hash of `cl.exe`, `c1xx.dll`, `c2.dll` or `link.exe` means a serviced toolset. Install the same Visual Studio version on both sides; a Visual Studio update can update the Windows SDK too. |
| `[libraries]` | The static C/C++ runtime (`libcmt.lib`, `libcpmt.lib` and `libvcruntime.lib` from the toolset, `libucrt.lib` from the Windows SDK) or an import library differs, and their code is linked in. `libucrt.lib` changes with the SDK revision (10.0.26100.*x*), which the SDK folder name `10.0.26100.0` does not show; the SDK is installed machine-wide, so another product (or a newer Visual Studio instance) can update it under a pinned Visual Studio. |
| `[options]` | CMake generated other compiler, resource compiler or linker options: another CMake version, or a changed `CMakeLists.txt`. |
| `[objects]` | The toolchain and options are the same but an object file is not: the headers differ (another SDK revision) or the sources do. |
| `[binary]` | Only the linked result differs: the linker or a library. The section hashes narrow it down (`.text` code, `.rdata` constants and the import table, `.rsrc` the resources). The `rich:` lines (the Rich header) list, per tool build, how many linked-in objects it produced: a library built by another compiler shows up as another `build` number. |

#### Upgrading the pinned toolchain

When you adopt a new MSVC toolset or Windows SDK version, update **both
locations** listed below to keep them in sync. A mismatch causes either a
build failure (CMake cannot find the requested toolset) or silent divergence
between local and CI builds.

##### Visual Studio release

Take the new release's *Build Tools* fixed-version bootstrapper from the
[Visual Studio 2026 release history](https://learn.microsoft.com/visualstudio/releases/2026/release-history).
The long hexadecimal folder in its URL is the SHA-256 of the file; check it
after downloading (`certutil -hashfile vs_BuildTools.exe SHA256`), and check
that the file's *Product version* (Properties, Details) is the release.
Update, in one commit:

1. **`build.cmd`** — `set EXPECTED_VS=18.XX.Y`
2. **`.github\workflows\build.yml`** — `VS_BUILDTOOLS_VERSION`,
   `VS_BUILDTOOLS_URL`, `VS_BUILDTOOLS_SHA256`
3. **`setup-build-environment-example.cmd`** — `VS_BUILDTOOLS_URL`,
   `VS_BUILDTOOLS_SHA256`

Then update your local Visual Studio to the same release. A new release can
bring a new `cl.exe`, so check the toolset below as well.

##### MSVC toolset

Identify the installed toolset version:

```
cl.exe /Bv
```

The path in the output contains the toolset directory, e.g.:
`...\VC\Tools\MSVC\`**`14.51`**`.36231\bin\...`

Use the first two numbers (`14.XX`) as the toolset token and the full
three-part `cl.exe` version (e.g. `19.51.36244`) as the exact compiler version.
Update:

1. **`build.cmd`** — the three pinned variables at the top of the file:
   ```
   set EXPECTED_CL=19.51.XXXXX
   set CMAKE_T=14.XX
   set CMAKE_SDK=10.0.XXXXX.X
   ```
2. **`.vsconfig`** — the `VC.Tools` component entry (this also covers the
   CI workflow, which installs the toolchain from `.vsconfig`):
   ```json
   "Microsoft.VisualStudio.Component.VC.14.XX.x86.x64"
   ```

##### Windows SDK

The SDK version is a five-digit build number, visible in VS Installer under
the installed *Windows 11 SDK* component (e.g. `10.0.`**`26100`**`.0`).
Update:

1. **`build.cmd`** — the `CMAKE_SDK` variable at the top of the file, which
   both `cmake` configure lines pass on:
   ```
   set CMAKE_SDK=10.0.NNNNN.0
   ```
2. **`.vsconfig`** — the SDK component entry (this also covers the
   CI workflow, which installs the toolchain from `.vsconfig`):
   ```json
   "Microsoft.VisualStudio.Component.Windows11SDK.NNNNN"
   ```

##### Visual Studio major version

Each major Visual Studio release increments the product version number in the
installation path (`\17\` for VS 2022, `\18\` for VS 2026, …). The build
uses the NMake Makefiles generator driven by `VsDevCmd.bat`, so no CMake
generator flag needs updating. What does change:

1. **`.vsconfig`** — the toolset and SDK component IDs change with each major
   VS release; update those using the guidance above.
2. **The pinned release** — a new major version has its own release history
   page; pin one of its releases as described in *Visual Studio release*
   above. `build.cmd` finds the installation through `vswhere`, which does not
   depend on the major version.

CMake comes with the Build Tools (`VC.CMake.Project` in `.vsconfig`), so a
new Visual Studio version also brings a matching CMake.

##### WebView2 SDK

Pick the new version on <https://www.nuget.org/packages/Microsoft.Web.WebView2>
(release versions only, no `-prerelease`), download the `.nupkg`, and check it
against the SHA-512 NuGet publishes in the package's catalog entry
(`packageHash` in
`https://api.nuget.org/v3/registration5-semver1/microsoft.web.webview2/<version>.json`
→ `catalogEntry`). Then put the version and the file's SHA-256 into
`TCCV_WEBVIEW2_VERSION` and `TCCV_WEBVIEW2_SHA256` in `src\CMakeLists.txt`, in
a commit of its own. The plugin asks for every newer interface at run time,
so a newer SDK never raises the oldest WebView2 Runtime the plugin works with.

##### After any toolchain change

Delete the stale CMake build trees so CMake picks up the new selection on the
next run:

```
rmdir /S /Q build\x64 build\x86
build.cmd
```

## The portable core

Everything that reads files and decides what is shown lives in `src/core/`,
in standard C++17 without any platform API: it builds and runs anywhere,
which makes it easy to test, fuzz and debug.

```sh
cmake -S src -B build/linux -DCMAKE_CXX_COMPILER=clang++ -DTCCV_SANITIZE=ON
cmake --build build/linux -j
ctest --test-dir build/linux --output-on-failure        # or ./build/linux/calcardtests [name filter]
./build/linux/calcardrender examples/icalendar/01-meeting-invitation.ics > page.html
./build/linux/calcardrender --text --utc-offset +0100 examples/vcard/02-vcard-3.0.vcf
```

`calcardrender` renders a file the way the plugin does, as HTML (open it in
any browser) or as text. Without `--utc-offset` it uses the system's time
zone and zone database; with it, the output is reproducible.

### Fuzzing

The input is untrusted and parsed inside Total Commander's process, so every
parser change should survive the fuzzer (clang only):

```sh
cmake -S src -B build/fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=RelWithDebInfo -DTCCV_FUZZ=ON
cmake --build build/fuzz --target fuzz_document
mkdir -p build/fuzz/corpus && find examples -type f ! -name '*.md' -exec cp {} build/fuzz/corpus/ \;
build/fuzz/fuzz_document -max_total_time=600 -max_len=16384 build/fuzz/corpus
```

`fuzz_document` runs parsing and both renderers with ASan and UBSan. The CI
workflow fuzzes for a minute on every push.

### Example files

`examples/` is documentation and test input at once: the test suite parses
and renders every file there and fails on any parser warning, on a
replacement character in the output, or on a link other than `http(s)`,
`mailto`, `tel` or an in-page anchor. When a feature is added, show it in an
example (and list it in `examples/README.md`). A file that is *meant* to be
broken belongs in a unit test instead.

Everything in the examples must be invented: RFC 2606 domains
(`example.com`, `.org`, `.net`), phone numbers reserved for fiction, made-up
names and places; pictures come from `src/tools/make_example_images.py`.
Keep the files' bytes intact (CRLF line ends, windows-1250, UTF-16):
`.gitattributes` stops Git from converting them, but an editor may not.

### Screenshots

The pictures in the README are example files rendered by `calcardrender`
and photographed by headless Chromium, the engine WebView2 is built on, in
the light and the dark theme. After a change to what the page looks like,
regenerate them on Linux (with `chromium` installed) and commit them along
with the change:

```sh
src/tools/make_screenshots.sh build/linux/calcardrender chromium
```

The script fixes the viewer's time zone and the current date, so the
pictures do not depend on where or when they are taken. It sets the height
of each picture to end between two cards; check them after a change of the
layout.

## Architecture

```
file bytes ─▶ contentline ─▶ vcard / icalendar ─▶ Document ─▶ view ─▶ render_html ─▶ WebView2
  │          (lines, params,   (Contact, Calendar,              (cards,     render_text ─▶ EDIT control
  │           charsets, tree)   Item, ...)                       fields)
  └─ .eml ─▶ mime (headers, MIME parts) ─▶ each calendar/contact part ─▶ contentline ...
```

- **`mime`** reads e-mail messages: it is chosen by content, not by file
  name (`LooksLikeMessage`: a header block with a usual field, and no
  `BEGIN:` first; an `.emlx` byte-count line and trailing property list
  are removed first by `UnwrapEmlx`). It decodes the headers that are shown (RFC 2047 encoded
  words, RFC 2231 parameters, the `Date`), walks `multipart/*` and
  forwarded `message/rfc822` parts, and transfer-decodes only the parts
  that hold calendar or contact data (by media type or file name),
  dropping exact duplicates. A part's `charset` becomes the legacy charset
  for its undeclared 8-bit text; it is not converted up front, so a
  vCard 2.1 `CHARSET=` inside still wins. Depth, part count and header
  count are bounded.

- **`contentline`** turns the shared line syntax of all three formats into a
  tree of components and properties: unfolding, parameters (with vCard 2.1's
  bare ones and RFC 6868 escapes), quoted-printable and base64, and the text
  charset per value (declared `CHARSET`, else UTF-8 if valid, else the legacy
  code page the plugin passes: the system's ANSI code page by default).
- **`vcard` / `icalendar`** build the models. Unknown properties are kept and
  shown under *Details*, so nothing in a file is silently dropped.
- **`datetime`** knows dates, durations, `VTIMEZONE` rules and recurrence
  rules, in words and expanded into dates (`ExpandRRule`, every check in
  RFC 5545's own examples is a test). Expansion is bounded by a budget of
  days checked, per rule and per document, so a rule that never matches
  (`BYMONTH=2;BYMONTHDAY=30`) costs a fixed amount and is shown as
  incomplete. Everything that needs the operating system goes through
  `Environment`: zone lookup, the viewer's own time zone, date formatting
  and the current time. The plugin fills it from Windows (`winutil.cpp`):
  Windows zone names through the Windows time-zone database, IANA names
  through ICU in `System32\icu.dll` (Windows 10 1903 and later). Tests use
  fixed values. Date style is a choice of `formatDate` / `formatTime` plus
  `Environment::iso` (set by `IsoDates`), which also changes the joint
  between date and time, adds the UTC offset to times shown in a zone
  other than the reader's (`ZoneSuffix` in `view.cpp`) and the form of
  dates without a year (`--03-16`);
  the tests and `calcardrender` default to English, the plugin to ISO.
- **`view`** decides what is shown and in which order; the two renderers
  only lay it out, so the page and the text view never disagree.

### The Windows plugin

`TCCalCardView.cpp` implements the Lister interface. `ListLoad` parses the
file and returns no window for a file without any event, task or contact,
so Total Commander tries the next plugin. The page view lives in
`webview.cpp`:

- One WebView2 environment per Total Commander process, created on first
  use, with its profile in `%LOCALAPPDATA%\TCCalCardView\WebView2`.
- **No network.** The browser processes start with switches that make every
  host name unresolvable and send every connection to a proxy that does not
  exist (`--host-resolver-rules`, `--proxy-server`), and with Chromium's
  background services off; SmartScreen checks, browser extensions, sign-in
  with the Windows account and crash uploads are off as well.
- The page is served from memory, through `WebResourceRequested`, under
  `https://tccalcardview.invalid/` (a name reserved never to resolve); any
  other request is answered with 403 by the plugin itself.
- Script is off for the page; the plugin's own `ExecuteScript` calls (scroll,
  copy, select all, search on old runtimes) still run, as WebView2
  documents. The page also carries a Content-Security-Policy forbidding
  scripts, frames and any resource except inline styles and `data:` images.
- Every navigation away from the page is cancelled. A link the user clicks
  (only `http`, `https`, `mailto` and `tel` exist in the page) opens with
  the default program through the shell. Downloads, new windows, external
  protocols and permission requests are refused.
- Keys: after loading, the plugin window keeps the focus, scrolls the page
  for the cursor keys and passes every other key to Lister. Once the page
  is clicked, it has the focus: then keys with Ctrl or Alt, function keys
  and Esc are still passed to Lister, but plain letters (`N`, `P`, `1`–`7`)
  go to the page.
- Without the WebView2 Runtime (or with `Renderer=text`), the plugin shows
  the text rendering in a read-only edit control.

### Known limitations

- **Only briefly tested on Windows.** The plugin builds with MSVC and has
  had a first test inside Total Commander; development happens on Linux,
  where it is compiled and linked with llvm-mingw. Points to check first
  on Windows: `ExecuteScript` with script disabled (scrolling with the
  keyboard, *Copy*), find (`F7`), printing, dark mode switching
  (`lc_newparams`), thumbnails, `.eml` and `.emlx` files.
- Rules more frequent than daily are described, not expanded. The dates
  of a series are listed in the event's own zone and shown in the viewer's;
  RDATE periods count by their start.
- Pictures behind URLs are never loaded (only embedded ones are shown), and
  `ATTACH`ments are listed, not opened.
- Search (`F7`, `F3`) cannot report "not found" on the page view: WebView2
  searches asynchronously, after Lister has asked for an answer.

## Diagnostics

- Render the file with `calcardrender` on any OS: the parser's notes about
  the file (unknown or malformed parts) are listed at the end of the page
  under *File details*, and in the plugin too.
- For WebView2 problems, Microsoft's
  [troubleshooting guide](https://learn.microsoft.com/microsoft-edge/webview2/concepts/troubleshooting)
  applies; deleting `%LOCALAPPDATA%\TCCalCardView\WebView2` resets the
  profile.

## Signing Policy

All commits merged into `main` must be signed. Tags `v*` must also be
signed. The repository's branch and tag protection rules enforce this
server-side — unsigned commits and tags are rejected on push.

Two distinct signing mechanisms are in use:

| What | Method | Key type |
|------|--------|----------|
| Git commits and annotated tags | SSH key signing | Your SSH key |
| Release ZIP files | GPG detached signature | Separate GPG key |

### Setting up SSH commit signing

You can reuse the same SSH key you already use to authenticate to GitHub.

**1. Register the key as a signing key on GitHub.**

Go to **Settings → SSH and GPG keys → New signing key** and paste your
public key. This is a separate entry from the authentication key, but
both entries can use the same key material.

**2. Configure Git for this repository.**

```
git config gpg.format ssh
git config user.signingkey "~/.ssh/id_ed25519.pub"
git config commit.gpgsign true
```

Replace `id_ed25519.pub` with your actual public key filename if
different. Omitting `--global` scopes these settings to this repository
only.

**3. Verify.**

```
git commit --allow-empty -m "test signing"
git log -1 --show-signature
```

Git should report `Good "git" signature` with your key fingerprint.

The same `gpg.format = ssh` setting is picked up by `git tag -s`, so
the release tagging step in *Release Process* below also uses your SSH
key automatically — no separate GPG key is needed for tags.

### GPG signing of release ZIPs

The distributable ZIP is signed with a GPG key (not the SSH key) to
produce a detached `.asc` signature that end users can verify without
having to trust GitHub's infrastructure. The signing key fingerprint is
`489C 5EC8 0FD6 2BE8 9E59  B4F7 19C1 3E8C E0F5 DB61` (available on
<https://keys.openpgp.org/>). The exact signing steps are in the
*Release Process* section below.

## Release Process

Releases are built and signed locally; no private key ever leaves the
developer's machine.

1. On a feature branch, set `version=X.Y.Z` (dropping the `-devel` suffix)
   and `release-date=` in `src\pluginst.inf`, and turn the `[Unreleased]`
   section of `CHANGELOG.md` into `## [vX.Y.Z] – YYYY-MM-DD` (and update the
   link references at its end: `[Unreleased]` compares `vX.Y.Z...HEAD`,
   `[vX.Y.Z]` compares with the previous tag or, for the first release,
   points at `releases/tag/vX.Y.Z`), in a final
   "Bump plugin version to vX.Y.Z" commit. Before the first release, the
   same commit also drops the "in development" note under the README's
   first picture and rewords the testing status in both *Known
   Limitations* sections (README and this file). Development after a
   release continues as `X.Y.Z-devel` of the next version.
2. Open a PR, get it reviewed, and merge into `main`.
3. On `main`, tag and push:
   ```
   git fetch && git checkout main && git pull
   git tag -s vX.Y.Z -m "Release X.Y.Z"
   git push origin vX.Y.Z
   ```
4. Run `build.cmd` locally to produce `dist\TCCalCardView.vX.Y.Z.zip`.
5. GPG-sign the ZIP:
   ```
   gpg --detach-sign --armor dist\TCCalCardView.vX.Y.Z.zip
   ```
   This creates `dist\TCCalCardView.vX.Y.Z.zip.asc`.
6. On the GitHub repository page, go to **Releases → Draft a new release**,
   select the `vX.Y.Z` tag, paste the CHANGELOG entry as the description,
   and attach both files (`.zip` and `.zip.asc`).

The CI workflow also produces the ZIP as a downloadable Actions artifact,
but that copy is unsigned and is intended for testing PRs only.

## License

This project is licensed under the Apache License 2.0 — see
[LICENSE.md](LICENSE.md) for the full text. Source files carry SPDX
identifiers (`SPDX-License-Identifier: Apache-2.0`). Release notes are in
[CHANGELOG.md](CHANGELOG.md).
