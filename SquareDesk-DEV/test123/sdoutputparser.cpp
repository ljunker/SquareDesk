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

#include "sdoutputparser.h"

#include <QRegularExpression>

// The line handling was moved here out of MainWindow::on_sd_add_new_line(); see the header.

SDOutputParser::SDOutputParser(QObject *parent)
    : QObject(parent)
{
}

void SDOutputParser::reset()
{
    m_lastLine = -1;
    m_lastNonEmptyLine = 0;
    m_wasNotDrawingPicture = true;
    m_hasSubsidiaryCallContinuation = false;
    m_lastLineWasResolve = false;
    m_resolveLines.clear();
    m_outputtingAvailableCalls = false;
    m_formation.clear();
}

QString SDOutputParser::abbreviateResolve(QString str)
{
    // Cleanup/shorten resolve line, so it doesn't expand the whole UI section.
    //   SD's promenade getouts name two ways home; keep the couples circulate one, e.g.
    //   "reverse promenade  (1/8 promenade, or couples 1/2 circulate, bend the line, you're home)"
    //   -> "rev promenade or couples 1/2 circulate, bend the line, you're home"
    static const QRegularExpression promenadeOrCouples(
        "^(reverse )?promenade\\s+\\(.* promenade, or (couples .*, bend the line, you're home)\\)$");
    str.replace(promenadeOrCouples, "\\1promenade or \\2");
    str.replace("reverse promenade", "rev promenade");

    str.replace("right and left grand", "RLG");
    str.replace("left allemande", "AL");
    str.replace("swing and promenade", "SwProm");
    str.replace("promenade", "prom");
    str.replace("couples", "COUPLES");
    str.replace("circulate", "circ");
    str.replace("bend the line", "BTL");
    str.replace("you're home", "HOME");
    str.replace("at home", "HOME");

    static const QRegularExpression parens("\\((.*)\\)");
    str.replace(parens, ", \\1"); // Promenade (1/2 promenade) --> Prom, 1/2 prom
    str = str.simplified(); // consolidate whitespace
    str.replace(" ,", ","); // get rid of extra space before comma
    return str;
}

void SDOutputParser::addLine(QString str, bool drawing_picture)
{
    if (m_outputtingAvailableCalls)
    {
        // we can't show "exit from the program" to the user as an allowable thing to double-click on!
        if (str.simplified().toLower() != "exit from the program") {
            emit availableCall(str);
        }
        return;
    }

    if (!drawing_picture)
    {
        str = str.trimmed();
        if (str.isEmpty())
            return;
        if (str == "(no matches)" || str == "SUBSIDIARY CALL")
        {
            emit resolveTextChanged(str);
        }
        if (m_lastLineWasResolve)
        {
            // SD wraps a long resolve at about 60 characters, e.g.
            //     promenade  (1/8 promenade, or couples 1/2 circulate, bend
            //     the line, you're home)
            //   so collect lines until the parentheses are closed (issue #17).  The label shows
            //   what we have so far, so an unfinished resolve is still visible.
            m_resolveLines.append(str);
            QString resolve = m_resolveLines.join(' ');
            emit resolveTextChanged(abbreviateResolve(resolve));
            if (resolve.count('(') <= resolve.count(')') || m_resolveLines.size() >= kMaxResolveLines) {
                m_lastLineWasResolve = false;
                m_resolveLines.clear();
            }
            emit outputLine(str);
            return;
        }
        if (str.startsWith("resolve is:"))
        {
            m_lastLineWasResolve = true;
            m_resolveLines.clear();
        }
    } else
    {
        emit resolveTextChanged(QString());
    }

    if (str.startsWith("SD -- square dance") || // startup time
        str.contains("current sequence will be aborted")) { // square your sets time
        // start of copyright section
        emit outputCleared();
    }

    if (str.toLower().endsWith("from squared set")) {
        // first command in the sequence is "from squared set"
        str = "1:   just as they are";
    }

    if (str.startsWith("Output file is") || str.contains("uiSquareDesk"))
    {
        // UNDO does "refresh", which spits out another of these:
        //    Sd 39.45 : db39.45 : uiSquareDesk-1.0.3
        // which needs to reset the lastNonEmptyLine counter.
        // then we will get the whole sequence from 1 to N again

        // OR end of copyright section, so reinit the engine
        m_lastLine = 0;
        m_lastNonEmptyLine = 0;
        emit sequenceRestarted();
        return;
    }

    while (str.length() > 1 && str[str.length() - 1] == '\n')
        str = str.left(str.length() - 1);

    if (drawing_picture)
    {
        if (m_wasNotDrawingPicture)
        {
            m_formation.clear();
        }
        m_wasNotDrawingPicture = false;
        m_formation.append(str);
        return; // Drawing the people happens over in MainWindow::on_sd_update_status_bar()
    }

    m_wasNotDrawingPicture = true;
    static const QRegularExpression regexMove("^\\s*(\\d+)\\:\\s*(.*)$"); // e.g. "2: call"
    QRegularExpressionMatch match = regexMove.match(str);
    if (match.hasMatch())
    {
        QString move = match.captured(2).trimmed();
        m_hasSubsidiaryCallContinuation = false;
        if (move.contains("[") && !move.contains("]")) {
            m_hasSubsidiaryCallContinuation = true;
        }
        m_lastLine = match.captured(1).toInt();
        if (m_lastLine > 0 && !move.isEmpty())
        {
            m_lastNonEmptyLine = qMax(m_lastNonEmptyLine, m_lastLine); // if we're here, lastLine means it's a non-empty line
            emit moveAdded(m_lastLine, match.captured(2));
        }
    } else if (m_hasSubsidiaryCallContinuation) {
        emit moveContinued(m_lastLine, str.trimmed());
        m_hasSubsidiaryCallContinuation = false;
    }

    emit outputLine(str);
}
