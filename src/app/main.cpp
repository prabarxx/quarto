// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <config.h>
#include <version.h>
#include <core/Application.h>
#include <core/ApplicationSettings.h>
#include <core/ColorSchemeFactory.h>
#include <core/ColorSchemeManager.h>
#include <core/FontIconPack.h>
#include <core/IconProvider.h>
#include <core/StyledIconPack.h>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QSettings>
#include <QStringList>
#include <cstring>
#include <iostream>
#include <memory>

#include "MainWindow.h"

int main(int argc, char* argv[]) {
  bool isBatch = false;
  bool isCliInfoOnly = false;
  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--") == 0) {
      break;
    }
    if (strcmp(argv[i], "--batch") == 0) {
      isBatch = true;
    } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "--help-all") == 0
               || strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
      isCliInfoOnly = true;
    }
  }

  if (isBatch
      || (isCliInfoOnly && qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))) {
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    qunsetenv("QT_QPA_PLATFORMTHEME");
  }

#if QT_VERSION_MAJOR == 5
  // Issue #97: Qt5 on Wayland can corrupt dialogs; use X11 unless opted out.
  if (!qEnvironmentVariableIsSet("QUARTO_NO_XCB_FALLBACK")
      && !qEnvironmentVariableIsSet("SCANTAILOR_NO_XCB_FALLBACK")) {
    if (qgetenv("XDG_SESSION_TYPE") == "wayland" && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
      qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("xcb"));
    }
  }
  QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
  QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
  // Issue #99: better quality with fractional UI scaling (125%, 150%, etc.)
  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
#endif
  Application app(argc, argv);

#ifdef _WIN32
  // Get rid of all references to Qt's installation directory.
  Application::setLibraryPaths(QStringList(Application::applicationDirPath()));
#endif

  // This information is used by QSettings and QCommandLineParser.
  Application::setApplicationName(APPLICATION_NAME);
  Application::setApplicationVersion(QString::fromUtf8(VERSION));
  Application::setOrganizationName(ORGANIZATION_NAME);

  QSettings::setDefaultFormat(QSettings::IniFormat);
  if (app.isPortableVersion()) {
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, app.getPortableConfigPath());
  }
  QSettings settings;

  app.installLanguage(ApplicationSettings::getInstance().getLanguage());

  {
    std::unique_ptr<ColorScheme> scheme
        = ColorSchemeFactory().create(ApplicationSettings::getInstance().getColorScheme());
    ColorSchemeManager::instance().setColorScheme(*scheme);
  }
  IconProvider::getInstance().setIconPack(StyledIconPack::createDefault());

  QCommandLineParser parser;
  parser.setApplicationDescription("Quarto - Interactive and batch post-processing tool for scanned pages and PDFs");
  parser.addHelpOption();
  parser.addVersionOption();

  QCommandLineOption batchOption("batch", "Run in batch mode without GUI.");
  parser.addOption(batchOption);

  QCommandLineOption inputOption("input", "Input PDF or image directory.", "path");
  parser.addOption(inputOption);

  QCommandLineOption outputPdfOption("output-pdf", "Destination path for generated PDF.", "path");
  parser.addOption(outputPdfOption);

  QCommandLineOption outputDirOption("output-dir", "Destination directory for processed images.", "path");
  parser.addOption(outputDirOption);

  QCommandLineOption modeOption("mode", "Output mode (mixed, bw, color).", "mode", "mixed");
  parser.addOption(modeOption);

  QCommandLineOption dpiOption("dpi", "Output DPI.", "dpi", "300");
  parser.addOption(dpiOption);

  QCommandLineOption threadsOption("threads", "Maximum worker threads (0 = RAM-aware auto).", "count", "0");
  parser.addOption(threadsOption);

  parser.addPositionalArgument("project", "Project file (.quarto / .ScanTailor)", "[project]");

  parser.process(app);

  if (parser.isSet(batchOption)) {
    std::unique_ptr<MainWindow> mainWnd(new MainWindow());
    const QString outPdf = parser.value(outputPdfOption);
    const int threads = parser.value(threadsOption).toInt();
    mainWnd->setupBatchMode(outPdf, true, threads);

    const QString outDir = parser.value(outputDirOption);
    const QString mode = parser.isSet(modeOption) ? parser.value(modeOption) : QString();
    int dpi = parser.isSet(dpiOption) ? parser.value(dpiOption).toInt() : 0;
    if (parser.isSet(dpiOption) && dpi <= 0) {
      std::cerr << "[quarto] Error: --dpi must be a positive integer." << std::endl;
      return 1;
    }

    if (parser.isSet(inputOption)) {
      const QString inputPath = parser.value(inputOption);
      const QString effectiveMode = mode.isEmpty() ? QStringLiteral("mixed") : mode;
      const int effectiveDpi = dpi > 0 ? dpi : 300;
      if (!mainWnd->createProjectFromInput(inputPath, outDir, effectiveMode, effectiveDpi)) {
        return 1;
      }
    } else if (!parser.positionalArguments().isEmpty()) {
      if (!mode.isEmpty() || dpi > 0 || !outDir.isEmpty()) {
        mainWnd->setBatchOutputOverrides(mode, dpi, outDir);
      }
      mainWnd->openProject(parser.positionalArguments().at(0));
    } else {
      std::cerr << "Batch mode requires either --input <file_or_dir> or a project file argument." << std::endl;
      return 1;
    }
    return Application::exec();
  }

  auto* mainWnd = new MainWindow();
  mainWnd->setAttribute(Qt::WA_DeleteOnClose);

  if (settings.value("mainWindow/maximized") == false) {
    mainWnd->show();
  } else {
    // mainWnd->showMaximized();  // Doesn't work for Windows.
    QTimer::singleShot(0, mainWnd, &QMainWindow::showMaximized);
  }

  if (!parser.positionalArguments().isEmpty()) {
    mainWnd->openProject(parser.positionalArguments().at(0));
  }
  return Application::exec();
}  // main
