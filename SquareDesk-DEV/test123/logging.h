/****************************************************************************
**
** Copyright (C) 2016-2026 Mike Pogue, Dan Lyke
** Contact: mpogue @ zenstarstudio.com
**
** This file is part of the SquareDesk application.
**
** $SQUAREDESK_BEGIN_LICENSE$
**
** Commercial License Usage
** For commercial licensing terms and conditions, contact the authors via the
** email address above.
**
** GNU General Public License Usage
** This file may be used under the terms of the GNU
** General Public License version 2.0 or (at your option) the GNU General
** Public license version 3 or any later version approved by the KDE Free
** Qt Foundation. The licenses are as published by the Free Software
** Foundation and appear in the file LICENSE.GPL2 and LICENSE.GPL3
** included in the packaging of this file.
**
** $SQUAREDESK_END_LICENSE$
**
****************************************************************************/
// Logging categories for debug output that is worth keeping (issue #14).
//
//   Instead of commenting qDebug() lines in and out, write
//       qCDebug(lcSdLevels) << "is C1:" << call;
//   and switch a category on at runtime, without recompiling:
//       QT_LOGGING_RULES="squaredesk.sd.levels.debug=true" SquareDesk
//   or for everything of ours:
//       QT_LOGGING_RULES="squaredesk.*.debug=true" SquareDesk
//   Debug output of every squaredesk category is off unless a rule turns it on.

#ifndef LOGGING_H
#define LOGGING_H

#include <QLoggingCategory>

// The SD engine: what the matcher made of the user's input.
Q_DECLARE_LOGGING_CATEGORY(lcSd)
// The SD tab: which level each call in the sequence is colored as.
Q_DECLARE_LOGGING_CATEGORY(lcSdLevels)

#endif // LOGGING_H
