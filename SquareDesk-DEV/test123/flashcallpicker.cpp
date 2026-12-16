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

#include "flashcallpicker.h"

#include <utility>

FlashCallPicker::FlashCallPicker(QRandomGenerator *rng)
    : m_rng(rng)
{
}

void FlashCallPicker::setCalls(const QStringList &calls)
{
    m_calls = calls;
    m_order.clear();
    for (int i = 0; i < m_calls.size(); i++) {
        m_order.append(i);
    }
    m_position = 0;
    shuffle();
}

QString FlashCallPicker::current() const
{
    if (m_order.isEmpty()) {
        return QString();
    }
    return m_calls.at(m_order.at(m_position));
}

void FlashCallPicker::advance()
{
    if (m_order.isEmpty()) {
        return;
    }
    m_position++;
    if (m_position < m_order.size()) {
        return;
    }

    // A new round.  Do not start it with the call that ended the last one.
    int last = m_order.last();
    m_position = 0;
    shuffle();
    if (m_order.size() > 1 && m_order.first() == last) {
        std::swap(m_order[0], m_order[1 + static_cast<int>(m_rng->bounded(m_order.size() - 1))]);
    }
}

void FlashCallPicker::shuffle()
{
    // Fisher-Yates
    for (int i = m_order.size() - 1; i > 0; i--) {
        int j = static_cast<int>(m_rng->bounded(i + 1));
        std::swap(m_order[i], m_order[j]);
    }
}
