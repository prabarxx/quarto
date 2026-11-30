// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_FOUNDATION_SAFEDELETINGQOBJECTPTR_H_
#define SCANTAILOR_FOUNDATION_SAFEDELETINGQOBJECTPTR_H_

#include <QMetaMethod>
#include <QMetaObject>
#include <QObject>

#include "NonCopyable.h"

template <typename T>
class SafeDeletingQObjectPtr {
  DECLARE_NON_COPYABLE(SafeDeletingQObjectPtr)

 public:
  explicit SafeDeletingQObjectPtr(T* obj = 0) : m_obj(obj) {}

  ~SafeDeletingQObjectPtr() {
    if (m_obj) {
      const QMetaObject* mo = m_obj->metaObject();
      for (int i = QObject::staticMetaObject.methodCount(); i < mo->methodCount(); ++i) {
        const QMetaMethod method = mo->method(i);
        if (method.methodType() == QMetaMethod::Signal) {
          QObject::disconnect(m_obj, method, nullptr, QMetaMethod());
        }
      }
      m_obj->deleteLater();
    }
  }

  void reset(T* other) { SafeDeletingQObjectPtr(other).swap(*this); }

  T& operator*() const { return *m_obj; }

  T* operator->() const { return m_obj; }

  T* get() const { return m_obj; }

  void swap(SafeDeletingQObjectPtr& other) {
    T* tmp = m_obj;
    m_obj = other.m_obj;
    other.m_obj = tmp;
  }

 private:
  T* m_obj;
};


template <typename T>
void swap(SafeDeletingQObjectPtr<T>& o1, SafeDeletingQObjectPtr<T>& o2) {
  o1.swap(o2);
}

#endif  // ifndef SCANTAILOR_FOUNDATION_SAFEDELETINGQOBJECTPTR_H_
