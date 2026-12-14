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

// Makes sense of the text lines the SD engine prints (issue #6).
//
//   SD prints the sequence, the dancer pictures, resolve hints and status lines as plain
//   text.  SDOutputParser keeps track of where in that output we are -- which call number,
//   whether we're inside a picture, whether the previous line said "resolve is:" -- and turns
//   each line into one or more signals.  MainWindow connects those to its widgets; this class
//   never touches the UI, so it can be unit tested (tests/tst_sdoutputparser).

#ifndef SDOUTPUTPARSER_H
#define SDOUTPUTPARSER_H

#include <QObject>
#include <QString>
#include <QStringList>

class SDOutputParser : public QObject
{
    Q_OBJECT

public:
    explicit SDOutputParser(QObject *parent = nullptr);

    // Back to the state of a newly started engine.
    void reset();

    // One line of SD output.  drawingPicture is true for the lines of a dancer picture.
    void addLine(QString line, bool drawingPicture);

    // Between these two, every line is an available call (the "?" list), not output.
    void beginAvailableCalls() { m_outputtingAvailableCalls = true; }
    void endAvailableCalls() { m_outputtingAvailableCalls = false; }

    // Forget that the previous line was "resolve is:" (e.g. after an undo).
    void clearPendingResolve()
    {
        m_lastLineWasResolve = false;
        m_resolveLines.clear();
    }

    // The number of the latest sequence line ("3:   swing thru" -> 3); -1 before any.
    int lastLine() const { return m_lastLine; }
    // The highest line number that held a call.
    int lastNonEmptyLine() const { return m_lastNonEmptyLine; }
    void setLastNonEmptyLine(int line) { m_lastNonEmptyLine = line; }

    // The lines of the latest dancer picture.
    const QStringList &formation() const { return m_formation; }
    void setFormation(const QStringList &formation) { m_formation = formation; }

    // The short form of a resolve hint, so it fits the resolve label:
    //   "reverse promenade  (1/8 promenade, or couples 1/2 circulate, bend the line, you're home)"
    //                               -> "rev prom or COUPLES 1/2 circ, BTL, HOME"
    //   "left allemande  (at home)" -> "AL, HOME"
    static QString abbreviateResolve(QString resolve);

signals:
    // A line of the available calls list (between beginAvailableCalls() and endAvailableCalls()),
    //   unless it is "exit from the program".
    void availableCall(const QString &line);
    // The text of the resolve label changed (empty: clear it).
    void resolveTextChanged(const QString &text);
    // SD started up or a new sequence began: the output so far is obsolete.
    void outputCleared();
    // SD reprints the sequence from line 1 (startup, change of level, undo).
    void sequenceRestarted();
    // Line `line` of the sequence is `call` (e.g. 2, "swing thru").
    void moveAdded(int line, const QString &call);
    // More text for the latest call: a subsidiary call that SD printed on the next line.
    void moveContinued(int line, const QString &text);
    // A line for the raw SD output list.
    void outputLine(const QString &line);

private:
    int m_lastLine = -1;
    int m_lastNonEmptyLine = 0;
    bool m_wasNotDrawingPicture = true;
    bool m_hasSubsidiaryCallContinuation = false;
    bool m_lastLineWasResolve = false;
    // The lines of the resolve after "resolve is:" so far; SD wraps long ones.
    QStringList m_resolveLines;
    // A resolve that never closes its parenthesis must not swallow the rest of the output.
    static constexpr int kMaxResolveLines = 3;
    bool m_outputtingAvailableCalls = false;
    QStringList m_formation;
};

#endif // SDOUTPUTPARSER_H
