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

// Comments in SD calls (issue #35).  The user writes comments in parentheses or braces around a
//   call; SD only knows prefix comments ("insert a comment"), so the other kinds are encoded into
//   one SD comment on the way in and decoded on the way out:
//
//     user input                    SD comment        call sent to SD
//     ( standalone )                standalone        nothing
//     ( prefix ) call               prefix            call
//     call ( suffix )               |suffix|          call
//     ( prefix ) call ( suffix )    prefix |suffix|   call

#ifndef SDCOMMENTSPLITTER_H
#define SDCOMMENTSPLITTER_H

#include <QString>
#include <QStringList>

namespace SDCommentSplitter
{
// {call} if the input has no comment, else {SD comment, call}.
QStringList userInputToSD(const QString &userInput);

// The line shown to the user for an SD comment (may be empty) and the call SD echoed.
QString sdToUserOutput(const QString &sdComment, const QString &call);

// Replaces the commas that are not inside a comment (by nothing: SD does not want them in a
//   call; or by a line break, when pasted text is split into calls).  A comment is the user's text.
QString removeCommasOutsideComments(const QString &line, const QString &replacement = QString());
} // namespace SDCommentSplitter

#endif // SDCOMMENTSPLITTER_H
