// Helper utilities for safe PDF inspection and extraction.

#ifndef SCANTAILOR_APP_PDFUTILS_H_
#define SCANTAILOR_APP_PDFUTILS_H_

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QtEndian>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace pdf_utils {

struct PdfAnalysis {
  bool ok = false;
  int totalPages = 0;
  bool canUsePdfImages = false;
  // Per-page physical (xDpi, yDpi) for pages 1..totalPages when canUsePdfImages is true.
  std::vector<std::pair<int, int>> pageDpis;
  QString error;
};

inline uint32_t pngCrc32(const unsigned char* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

/**
 * Updates or inserts a PNG pHYs chunk with the requested physical DPI without
 * decoding or re-encoding pixel data.
 */
inline bool setPngDpi(const QString& pngPath, int xDpi, int yDpi) {
  if (xDpi <= 0 || yDpi <= 0) {
    return false;
  }

  static constexpr unsigned char kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};

  const uint32_t ppuX = static_cast<uint32_t>(std::lround(static_cast<double>(xDpi) * 1000.0 / 25.4));
  const uint32_t ppuY = static_cast<uint32_t>(std::lround(static_cast<double>(yDpi) * 1000.0 / 25.4));

  unsigned char typeAndData[13];
  typeAndData[0] = 'p';
  typeAndData[1] = 'H';
  typeAndData[2] = 'Y';
  typeAndData[3] = 's';
  qToBigEndian(ppuX, typeAndData + 4);
  qToBigEndian(ppuY, typeAndData + 8);
  typeAndData[12] = 1;  // PNG_RESOLUTION_METER

  const uint32_t crc = pngCrc32(typeAndData, sizeof(typeAndData));
  unsigned char crcBe[4];
  qToBigEndian(crc, crcBe);

  QFile file(pngPath);
  if (!file.open(QIODevice::ReadWrite)) {
    return false;
  }

  unsigned char sig[8];
  if (file.read(reinterpret_cast<char*>(sig), 8) != 8 || std::memcmp(sig, kPngSig, 8) != 0) {
    return false;
  }

  qint64 ihdrEndPos = -1;
  while (!file.atEnd()) {
    const qint64 chunkPos = file.pos();
    unsigned char hdr[8];
    if (file.read(reinterpret_cast<char*>(hdr), 8) != 8) {
      return false;
    }
    const uint32_t chunkLen = qFromBigEndian<uint32_t>(hdr);
    const qint64 nextPos = chunkPos + 8 + static_cast<qint64>(chunkLen) + 4;

    if (std::memcmp(hdr + 4, "IHDR", 4) == 0) {
      ihdrEndPos = nextPos;
    } else if (std::memcmp(hdr + 4, "pHYs", 4) == 0 && chunkLen == 9) {
      // Patch payload + CRC in-place (13 bytes, zero recompression).
      if (!file.seek(chunkPos + 8)) {
        return false;
      }
      if (file.write(reinterpret_cast<const char*>(typeAndData + 4), 9) != 9) {
        return false;
      }
      if (file.write(reinterpret_cast<const char*>(crcBe), 4) != 4) {
        return false;
      }
      file.flush();
      return true;
    } else if (std::memcmp(hdr + 4, "IDAT", 4) == 0 || std::memcmp(hdr + 4, "IEND", 4) == 0) {
      break;
    }

    if (!file.seek(nextPos)) {
      return false;
    }
  }

  if (ihdrEndPos < 8) {
    return false;
  }

  // No existing pHYs chunk: insert a 21-byte pHYs chunk right after IHDR.
  if (!file.seek(0)) {
    return false;
  }
  const QByteArray fullData = file.readAll();
  if (fullData.size() < ihdrEndPos) {
    return false;
  }

  unsigned char chunkLenBe[4];
  qToBigEndian(static_cast<uint32_t>(9), chunkLenBe);

  QByteArray physChunk;
  physChunk.reserve(21);
  physChunk.append(reinterpret_cast<const char*>(chunkLenBe), 4);
  physChunk.append(reinterpret_cast<const char*>(typeAndData), 13);
  physChunk.append(reinterpret_cast<const char*>(crcBe), 4);

  if (!file.seek(0) || !file.resize(0)) {
    return false;
  }
  if (file.write(fullData.constData(), ihdrEndPos) != ihdrEndPos) {
    return false;
  }
  if (file.write(physChunk) != physChunk.size()) {
    return false;
  }
  const qint64 tailLen = fullData.size() - ihdrEndPos;
  if (file.write(fullData.constData() + ihdrEndPos, tailLen) != tailLen) {
    return false;
  }
  file.flush();
  return true;
}

inline PdfAnalysis analyzePdf(const QString& pdfFile) {
  PdfAnalysis result;

  if (!QFileInfo::exists(pdfFile)) {
    result.error = QStringLiteral("PDF file does not exist: ") + pdfFile;
    return result;
  }

  // Step 1: Query total page count via pdfinfo.
  {
    QProcess infoProc;
    infoProc.start(QStringLiteral("pdfinfo"), QStringList() << QStringLiteral("--") << pdfFile);
    if (!infoProc.waitForStarted(5000)) {
      result.error = QStringLiteral("Unable to start 'pdfinfo'. Please ensure poppler-utils is installed.");
      return result;
    }
    if (!infoProc.waitForFinished(15000)) {
      infoProc.kill();
      infoProc.waitForFinished(1000);
      result.error = QStringLiteral("'pdfinfo' timed out while inspecting the PDF.");
      return result;
    }
    if (infoProc.exitStatus() != QProcess::NormalExit || infoProc.exitCode() != 0) {
      const QString stderrStr = QString::fromUtf8(infoProc.readAllStandardError()).trimmed();
      result.error = stderrStr.isEmpty() ? QStringLiteral("Failed to read PDF metadata with pdfinfo.") : stderrStr;
      return result;
    }

    const QString output = QString::fromUtf8(infoProc.readAllStandardOutput());
    static const QRegularExpression rePages(QStringLiteral(R"(Pages:\s+(\d+))"));
    const QRegularExpressionMatch match = rePages.match(output);
    if (!match.hasMatch()) {
      result.error = QStringLiteral("Could not determine the number of pages in the PDF.");
      return result;
    }
    result.totalPages = match.captured(1).toInt();
    if (result.totalPages <= 0) {
      result.error = QStringLiteral("PDF contains zero pages.");
      return result;
    }
  }

  result.ok = true;

  // Step 2: Check whether any page has a non-zero /Rotate attribute and record physical page sizes (in pts).
  // pdfimages ignores PDF page rotation, so rotated PDFs must be rendered with pdftoppm.
  bool allRotZero = false;
  std::vector<std::pair<double, double>> pageSizesPts(static_cast<size_t>(result.totalPages + 1), {0.0, 0.0});
  {
    QProcess rotProc;
    rotProc.start(QStringLiteral("pdfinfo"),
                  QStringList() << QStringLiteral("-f") << QStringLiteral("1") << QStringLiteral("-l")
                                << QString::number(result.totalPages) << QStringLiteral("--") << pdfFile);
    if (rotProc.waitForFinished(15000) && rotProc.exitStatus() == QProcess::NormalExit && rotProc.exitCode() == 0) {
      const QString output = QString::fromUtf8(rotProc.readAllStandardOutput());
      static const QRegularExpression reSize(
          QStringLiteral(R"(Page\s+(\d+)\s+size:\s+([0-9]+(?:\.[0-9]+)?)\s+x\s+([0-9]+(?:\.[0-9]+)?)\s+pts)"));
      QRegularExpressionMatchIterator sizeIt = reSize.globalMatch(output);
      while (sizeIt.hasNext()) {
        const QRegularExpressionMatch sm = sizeIt.next();
        const int p = sm.captured(1).toInt();
        if (p >= 1 && p <= result.totalPages) {
          pageSizesPts[static_cast<size_t>(p)] = {sm.captured(2).toDouble(), sm.captured(3).toDouble()};
        }
      }

      static const QRegularExpression reRot(QStringLiteral(R"(Page\s+\d+\s+rot:\s+(\d+))"));
      QRegularExpressionMatchIterator it = reRot.globalMatch(output);
      int matchedPages = 0;
      bool anyRotated = false;
      while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        ++matchedPages;
        if (m.captured(1).toInt() != 0) {
          anyRotated = true;
          break;
        }
      }
      if (!anyRotated && matchedPages == result.totalPages) {
        allRotZero = true;
      }
    }
  }

  if (!allRotZero) {
    result.canUsePdfImages = false;
    return result;
  }

  // Step 3: Inspect embedded image objects via `pdfimages -list`.
  // Only allow fast pdfimages extraction when EVERY page has strictly 1 raster `image`
  // object and NO masks/smasks/stencils or extra fragments. Also extract the true per-page
  // physical DPI (x-ppi, y-ppi) because `pdfimages -png` stamps a bogus 72 DPI pHYs chunk.
  {
    QProcess listProc;
    listProc.start(QStringLiteral("pdfimages"), QStringList() << QStringLiteral("-list") << QStringLiteral("--") << pdfFile);
    if (!listProc.waitForFinished(15000) || listProc.exitStatus() != QProcess::NormalExit || listProc.exitCode() != 0) {
      result.canUsePdfImages = false;
      return result;
    }

    const QString output = QString::fromUtf8(listProc.readAllStandardOutput());
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    std::vector<int> imagesPerPage(static_cast<size_t>(result.totalPages + 1), 0);
    std::vector<std::pair<int, int>> dpisPerPage(static_cast<size_t>(result.totalPages + 1), {300, 300});
    bool pastHeader = false;
    bool safe = true;

    int widthCol = 3;
    int heightCol = 4;
    int xPpiCol = 12;
    int yPpiCol = 13;

    for (const QString& rawLine : lines) {
      const QString line = rawLine.trimmed();
      if (!pastHeader) {
        if (line.startsWith(QStringLiteral("---"))) {
          pastHeader = true;
        } else {
          const QStringList hdrCols = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
          for (int c = 0; c < hdrCols.size(); ++c) {
            if (hdrCols[c] == QStringLiteral("width")) widthCol = c;
            else if (hdrCols[c] == QStringLiteral("height")) heightCol = c;
            else if (hdrCols[c] == QStringLiteral("x-ppi")) xPpiCol = c;
            else if (hdrCols[c] == QStringLiteral("y-ppi")) yPpiCol = c;
          }
        }
        continue;
      }
      const QStringList cols = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
      if (cols.size() < 5) {
        continue;
      }
      bool pageOk = false;
      const int pageNum = cols[0].toInt(&pageOk);
      const QString& objType = cols[2];
      if (!pageOk || pageNum < 1 || pageNum > result.totalPages) {
        safe = false;
        break;
      }
      if (objType != QStringLiteral("image")) {
        // Mask, smask, stencil, etc. -> must composite via pdftoppm.
        safe = false;
        break;
      }
      imagesPerPage[static_cast<size_t>(pageNum)]++;
      if (imagesPerPage[static_cast<size_t>(pageNum)] > 1) {
        // Multiple image fragments on a single page -> must render via pdftoppm.
        safe = false;
        break;
      }

      const int imgW = (widthCol < cols.size()) ? cols[widthCol].toInt() : 0;
      const int imgH = (heightCol < cols.size()) ? cols[heightCol].toInt() : 0;
      int xDpi = 0;
      int yDpi = 0;
      if (xPpiCol < cols.size() && yPpiCol < cols.size()) {
        bool xOk = false;
        bool yOk = false;
        const double xVal = cols[xPpiCol].toDouble(&xOk);
        const double yVal = cols[yPpiCol].toDouble(&yOk);
        if (xOk && yOk && xVal > 0.0 && yVal > 0.0) {
          xDpi = static_cast<int>(std::lround(xVal));
          yDpi = static_cast<int>(std::lround(yVal));
        }
      }

      // Fallback to PDF physical page size from pdfinfo if x-ppi/y-ppi wasn't reported.
      if ((xDpi <= 0 || yDpi <= 0) && imgW > 0 && imgH > 0) {
        const auto& pts = pageSizesPts[static_cast<size_t>(pageNum)];
        if (pts.first > 0.0 && pts.second > 0.0) {
          xDpi = static_cast<int>(std::lround(imgW / (pts.first / 72.0)));
          yDpi = static_cast<int>(std::lround(imgH / (pts.second / 72.0)));
        }
      }

      // Guard against invalid or absurdly low DPIs (e.g. giant 72-DPI page box -> >500mm).
      const bool xTooSmallForSize = (xDpi > 0 && imgW > 0 && xDpi < 150 && (imgW * 25.4 / xDpi) > 500.0);
      const bool yTooSmallForSize = (yDpi > 0 && imgH > 0 && yDpi < 150 && (imgH * 25.4 / yDpi) > 500.0);
      if (xDpi < 72 || xDpi > 9999 || yDpi < 72 || yDpi > 9999 || xTooSmallForSize || yTooSmallForSize) {
        xDpi = 300;
        yDpi = 300;
      }

      dpisPerPage[static_cast<size_t>(pageNum)] = {xDpi, yDpi};
    }

    if (safe && pastHeader) {
      for (int p = 1; p <= result.totalPages; ++p) {
        if (imagesPerPage[static_cast<size_t>(p)] != 1) {
          safe = false;
          break;
        }
      }
      result.canUsePdfImages = safe;
      if (safe) {
        result.pageDpis.reserve(static_cast<size_t>(result.totalPages));
        for (int p = 1; p <= result.totalPages; ++p) {
          result.pageDpis.push_back(dpisPerPage[static_cast<size_t>(p)]);
        }
      }
    }
  }

  return result;
}

}  // namespace pdf_utils

#endif  // SCANTAILOR_APP_PDFUTILS_H_
