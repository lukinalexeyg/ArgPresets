#ifndef QTTASKTREEEXPORTS_H
#define QTTASKTREEEXPORTS_H

#include <QtCore/qcompilerdetection.h>
#include <QtCore/qtconfigmacros.h>
#include <QtCore/qtdeprecationmarkers.h>

#if defined(QT_SHARED) || !defined(QT_STATIC)
#  if defined(QT_BUILD_TASKTREE_LIB)
#    define Q_TASKTREE_EXPORT Q_DECL_EXPORT
#  else
#    define Q_TASKTREE_EXPORT Q_DECL_IMPORT
#  endif
#else
#  define Q_TASKTREE_EXPORT
#endif

#define QT_TASKTREE_INLINE_SINCE(major, minor) inline
#define QT_TASKTREE_INLINE_IMPL_SINCE(major, minor) 1

#endif
