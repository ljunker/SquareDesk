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

// Picks the flash calls shown while patter plays (issue #41).
//
// The calls are shown in a shuffled order and every call is shown once before any call is
//   shown again (a permutation, not independent random draws).  When the list is used up it
//   is shuffled again, and the first call of the new round is never the call shown last.

#ifndef FLASHCALLPICKER_H
#define FLASHCALLPICKER_H

#include <QList>
#include <QRandomGenerator>
#include <QString>
#include <QStringList>

class FlashCallPicker
{
public:
    explicit FlashCallPicker(QRandomGenerator *rng = QRandomGenerator::global());

    // Replaces the calls and starts a new round.
    void setCalls(const QStringList &calls);
    const QStringList &calls() const { return m_calls; }
    bool isEmpty() const { return m_calls.isEmpty(); }

    // The call shown now; empty if there are no calls.
    QString current() const;

    // Moves on to the next call of the round (reshuffling when the round is over).
    void advance();

private:
    void shuffle();

    QRandomGenerator *m_rng;
    QStringList m_calls;
    QList<int> m_order; // a permutation of 0 .. m_calls.size()-1
    int m_position = 0; // index into m_order of the current call
};

#endif // FLASHCALLPICKER_H
