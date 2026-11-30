// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ProjectOpeningContext.h"

#include <QMessageBox>
#include <cassert>

#include "FixDpiDialog.h"
#include "ImageMetadata.h"
#include "ProjectPages.h"
#include "version.h"

ProjectOpeningContext::ProjectOpeningContext(QWidget* parent,
                                             const QString& projectFile,
                                             const QDomDocument& doc,
                                             bool headless,
                                             int fallbackDpi)
    : m_projectFile(projectFile),
      m_reader(doc, projectFile),
      m_parent(parent),
      m_headless(headless),
      m_fallbackDpi(fallbackDpi > 0 ? fallbackDpi : 300) {}

ProjectOpeningContext::~ProjectOpeningContext() {
  // Deleting a null pointer is OK.
  delete m_fixDpiDialog;
}

void ProjectOpeningContext::proceed() {
  if (!m_reader.success()) {
    deleteLater();
    QString errMsg;
    if (!m_reader.getVersion().isNull() && (m_reader.getVersion().toInt() != PROJECT_VERSION)) {
      errMsg = tr("The project file is not compatible with the current application version.");
      if (m_headless) {
        emit failed(errMsg);
        return;
      }
      QMessageBox::warning(m_parent, tr("Error"), errMsg);
      return;
    }

    errMsg = tr("Unable to interpret the project file.");
    if (m_headless) {
      emit failed(errMsg);
      return;
    }
    QMessageBox::critical(m_parent, tr("Error"), errMsg);
    return;
  }

  if (m_reader.pages()->validateDpis()) {
    deleteLater();
    emit done(this);
    return;
  }

  if (m_headless) {
    std::vector<ImageFileInfo> files = m_reader.pages()->toImageFileInfo();
    for (ImageFileInfo& file : files) {
      for (ImageMetadata& meta : file.imageInfo()) {
        if (!meta.isDpiOK()) {
          meta.setDpi(Dpi(m_fallbackDpi, m_fallbackDpi));
        }
      }
    }
    m_reader.pages()->updateMetadataFrom(files);
    deleteLater();
    emit done(this);
    return;
  }

  showFixDpiDialog();
}

void ProjectOpeningContext::fixedDpiSubmitted() {
  m_reader.pages()->updateMetadataFrom(m_fixDpiDialog->files());
  emit done(this);
}

void ProjectOpeningContext::fixDpiDialogDestroyed() {
  deleteLater();
}

void ProjectOpeningContext::showFixDpiDialog() {
  assert(!m_fixDpiDialog);
  m_fixDpiDialog = new FixDpiDialog(m_reader.pages()->toImageFileInfo(), m_parent);
  m_fixDpiDialog->setAttribute(Qt::WA_DeleteOnClose);
  m_fixDpiDialog->setAttribute(Qt::WA_QuitOnClose, false);
  if (m_parent) {
    m_fixDpiDialog->setWindowModality(Qt::WindowModal);
  }
  connect(m_fixDpiDialog, SIGNAL(accepted()), this, SLOT(fixedDpiSubmitted()));
  connect(m_fixDpiDialog, SIGNAL(destroyed(QObject*)), this, SLOT(fixDpiDialogDestroyed()));
  m_fixDpiDialog->show();
}
