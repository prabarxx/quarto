# Quarto

**Quarto** is an interactive and batch post-processing tool for scanned books, documents, and PDFs. It is an independent GPLv3 fork built on top of [ScanTailor Advanced](https://github.com/ScanTailor-Advanced/scantailor-advanced) (`v1.2.1`), focused on direct PDF workflows, headless automation, memory safety, and reliable automatic margins.

## Highlights & Improvements

- **Direct PDF Import & Export**: Open PDFs directly (fast lossless extraction via `pdfimages` with true per-page DPI detection and safe fallback to `pdftoppm`) and export processed documents straight to PDF (`img2pdf`).
- **Headless `--batch` CLI Mode**: Run the full ScanTailor pipeline offscreen (`--batch --input <pdf_or_dir> --output-pdf <out.pdf> --mode mixed|bw|color --dpi 300 --threads N`) for automation and scripting.
- **RAM-Aware Threading & OOM Protection**: Automatically caps worker threads based on system RAM (`QUARTO_MAX_THREADS` override supported) and guards against absurd output dimensions caused by invalid low-DPI metadata.
- **Fixed Automatic Margins & Page Layout**:
  - Prevents negative margins and content cropping when `contentRect` overflows `pageRect` or on blank pages.
  - Prevents deskew rotation bounding boxes from bloating automatic margins and aggregate page sizes.
  - Fixes asymmetric hard margins in `Auto` / `Original` alignment modes.
  - Fixes `Apply To...`, mid-drag reload, DPI change invalidation, and `ContentBoxFinder` / `PageFinder` coordinate mapping.
- **Backward-Compatible Projects**: Saves projects as `.quarto` and opens both `.quarto` and legacy `.ScanTailor` project files.

## Building from Source (Linux)

### Dependencies
- CMake ≥ 3.9, Ninja (or Make), C++17 compiler (GCC / Clang)
- Qt 6 (or Qt 5): Core, Gui, Widgets, Xml, Network, OpenGL, Svg, LinguistTools
- Boost, libjpeg, libpng, libtiff, zlib
- Optional runtime tools for PDF import/export: `poppler-utils` (`pdfinfo`, `pdfimages`, `pdftoppm`) and `img2pdf`

### Compile & Install

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=~/.local
cmake --build build -j$(nproc)
cmake --install build
```

### Run Unit Tests

```bash
./build/core_tests
QT_QPA_PLATFORM=offscreen ./build/qt_tests
```

## Headless Batch Usage

```bash
quarto --batch \
  --input /path/to/scanned.pdf \
  --output-pdf /path/to/clean.pdf \
  --mode mixed \
  --dpi 300
```

## Credits & License

Quarto is licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)).

Quarto builds on the work of the ScanTailor community:
- **Joseph Artsimovich** — original ScanTailor creator
- **4lex4** and the **ScanTailor-Advanced** contributors — ScanTailor Advanced
- **Petr Kovář**, **Vadim Kuznetsov**, **monday2000**, **Alexander Trufanov**, **U235**, **Robert B.**, **Andrey Bergman** — upstream algorithms and enhancements
