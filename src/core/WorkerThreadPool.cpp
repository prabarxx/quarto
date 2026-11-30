// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "WorkerThreadPool.h"

#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <QThread>
#include <QThreadPool>
#include <algorithm>
#include <utility>

#include "OutOfMemoryHandler.h"

class WorkerThreadPool::TaskResultEvent : public QEvent {
 public:
  TaskResultEvent(BackgroundTaskPtr task, FilterResultPtr result)
      : QEvent(User), m_task(std::move(task)), m_result(std::move(result)) {}

  const BackgroundTaskPtr& task() const { return m_task; }

  const FilterResultPtr& result() const { return m_result; }

 private:
  BackgroundTaskPtr m_task;
  FilterResultPtr m_result;
};


WorkerThreadPool::WorkerThreadPool(QObject* parent) : QObject(parent), m_pool(new QThreadPool(this)) {
  updateNumberOfThreads();
}

WorkerThreadPool::~WorkerThreadPool() = default;

void WorkerThreadPool::shutdown() {
  m_pool->waitForDone();
}

bool WorkerThreadPool::hasSpareCapacity() const {
  return m_pool->activeThreadCount() < m_pool->maxThreadCount();
}

void WorkerThreadPool::submitTask(const BackgroundTaskPtr& task) {
  class Runnable : public QRunnable {
   public:
    Runnable(WorkerThreadPool& owner, BackgroundTaskPtr task) : m_owner(owner), m_task(std::move(task)) {
      setAutoDelete(true);
    }

    void run() override {
      if (m_task->isCancelled()) {
        return;
      }

      try {
        const FilterResultPtr result((*m_task)());
        if (result) {
          QCoreApplication::postEvent(&m_owner, new TaskResultEvent(m_task, result));
        }
      } catch (const std::bad_alloc&) {
        OutOfMemoryHandler::instance().handleOutOfMemorySituation();
      }
    }

   private:
    WorkerThreadPool& m_owner;
    BackgroundTaskPtr m_task;
  };


  updateNumberOfThreads();
  m_pool->start(new Runnable(*this, task));
}  // WorkerThreadPool::submitTask

void WorkerThreadPool::customEvent(QEvent* event) {
  if (auto* evt = dynamic_cast<TaskResultEvent*>(event)) {
    emit taskResult(evt->task(), evt->result());
  }
}

void WorkerThreadPool::setMaxThreadsOverride(int threads) {
  m_maxThreadsOverride = threads;
  updateNumberOfThreads();
}

int WorkerThreadPool::recommendedThreadCount() {
  int maxThreads = QThread::idealThreadCount();
  if (maxThreads < 1) {
    maxThreads = 1;
  }
  // Restricting num of processors for 32-bit due to
  // address space constraints.
  if (sizeof(void*) <= 4) {
    maxThreads = std::min(maxThreads, 2);
  }

#ifdef Q_OS_LINUX
  QFile memInfo(QStringLiteral("/proc/meminfo"));
  if (memInfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
    const QString content = QString::fromLatin1(memInfo.readAll());
    static const QRegularExpression re(QStringLiteral("MemTotal:\\s+(\\d+)\\s+kB"));
    const QRegularExpressionMatch m = re.match(content);
    if (m.hasMatch()) {
      const qint64 memMiB = m.captured(1).toLongLong() / 1024;
      // Reserve ~2 GiB per concurrent page-processing thread to avoid OOM/freezes.
      const int ramSafeThreads = std::max(1, static_cast<int>(memMiB / 2048));
      maxThreads = std::min(maxThreads, ramSafeThreads);
    }
  }
#endif
  return maxThreads;
}

void WorkerThreadPool::updateNumberOfThreads() {
  int hardwareMax = QThread::idealThreadCount();
  if (hardwareMax < 1) {
    hardwareMax = 1;
  }
  if (sizeof(void*) <= 4) {
    hardwareMax = std::min(hardwareMax, 2);
  }

  int numThreads = recommendedThreadCount();

  if (m_settings.contains("settings/batch_processing_threads")) {
    const int configured = m_settings.value("settings/batch_processing_threads").toInt();
    if (configured > 0) {
      numThreads = configured;
    }
  }

  bool envOk = false;
  int envThreads = qEnvironmentVariableIntValue("QUARTO_MAX_THREADS", &envOk);
  if (!envOk || envThreads <= 0) {
    envThreads = qEnvironmentVariableIntValue("SCANTAILOR_MAX_THREADS", &envOk);
  }
  if (envOk && envThreads > 0) {
    numThreads = envThreads;
  }

  if (m_maxThreadsOverride > 0) {
    numThreads = m_maxThreadsOverride;
  }

  numThreads = std::clamp(numThreads, 1, hardwareMax);
  m_pool->setMaxThreadCount(numThreads);
}
