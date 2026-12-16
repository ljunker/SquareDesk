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

#include "sdcommentsplitter.h"

#include <QRegularExpression>

namespace SDCommentSplitter
{
QStringList userInputToSD(const QString &userInput)
{
    const QString input = userInput.trimmed();

    // ( standalone ) -- checked first, so that it matches the whole line
    static const QRegularExpression standalone("^[\\(\\{]([^\\(\\)\\{\\}]*)[\\)\\}]$");
    QRegularExpressionMatch m = standalone.match(input);
    if (m.hasMatch()) {
        return {m.captured(1).simplified(), QStringLiteral("nothing")};  // "nothing" is a call SD allows
    }

    // ( prefix ) call ( suffix )
    static const QRegularExpression both("^[\\(\\{]([^\\(\\)\\{\\}]*)[\\)\\}]\\s*([^\\(\\)\\{\\}]+?)\\s*[\\(\\{]([^\\(\\)\\{\\}]*)[\\)\\}]$");
    m = both.match(input);
    if (m.hasMatch()) {
        return {m.captured(1).simplified() + " |" + m.captured(3).simplified() + "|", m.captured(2).simplified()};
    }

    // call ( suffix )
    static const QRegularExpression suffix("^([^\\(\\)\\{\\}]+?)\\s*[\\(\\{]([^\\(\\)\\{\\}]*)[\\)\\}]$");
    m = suffix.match(input);
    if (m.hasMatch()) {
        return {"|" + m.captured(2).simplified() + "|", m.captured(1).simplified()};
    }

    // ( prefix ) call
    static const QRegularExpression prefix("^[\\(\\{]([^\\(\\)\\{\\}]*)[\\)\\}]\\s*([^\\(\\)\\{\\}]+)$");
    m = prefix.match(input);
    if (m.hasMatch()) {
        return {m.captured(1).simplified(), m.captured(2).simplified()};
    }

    return {userInput};  // no comment (or one in the middle of the call, which is left alone)
}

QString sdToUserOutput(const QString &sdComment, const QString &call)
{
    if (sdComment.isEmpty()) {
        return call;
    }
    if (call.compare("nothing", Qt::CaseInsensitive) == 0) {
        return "(" + sdComment.simplified() + ")";  // standalone comment
    }

    static const QRegularExpression suffixPart("\\|([^|]*)\\|");
    QString suffixText;
    QRegularExpressionMatch m = suffixPart.match(sdComment);
    if (m.hasMatch()) {
        suffixText = m.captured(1).simplified();
    }
    QString prefixText = sdComment;
    prefixText.remove(suffixPart);
    prefixText.remove('|');
    prefixText = prefixText.simplified();

    QString result = call;
    if (!prefixText.isEmpty()) {
        result = "(" + prefixText + ") " + result;
    }
    if (!suffixText.isEmpty()) {
        result += " (" + suffixText + ")";
    }
    return result;
}

QString removeCommasOutsideComments(const QString &line, const QString &replacement)
{
    QString out;
    out.reserve(line.size());
    int depth = 0;
    for (const QChar c : line) {
        if (c == '(' || c == '{') {
            depth++;
        } else if ((c == ')' || c == '}') && depth > 0) {
            depth--;
        } else if (c == ',' && depth == 0) {
            out += replacement;
            continue;
        }
        out += c;
    }
    return out;
}
} // namespace SDCommentSplitter
