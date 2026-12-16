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

#include "songmarkers.h"

#include <cmath>

namespace SongMarkers
{
float nearby(const markerSet &markers, float pos, float tolerance)
{
    for (auto it = markers.cbegin(); it != markers.cend(); ++it) {
        if (std::fabs(pos - it.key()) <= tolerance) {
            return it.key();
        }
    }
    return -1.0f;
}

bool toggle(markerSet &markers, float pos, float tolerance)
{
    bool removed = false;
    for (auto it = markers.begin(); it != markers.end();) {
        if (std::fabs(pos - it.key()) <= tolerance) {
            it = markers.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (!removed && pos >= 0.0f && pos <= 1.0f) {
        markers.insert(pos, 0);
        return true;
    }
    return false;
}

float next(const markerSet &markers, float pos, float gap)
{
    for (auto it = markers.cbegin(); it != markers.cend(); ++it) {
        if (it.key() > pos + gap) {
            return it.key();
        }
    }
    return -1.0f;
}

float previous(const markerSet &markers, float pos, float gap)
{
    float found = -1.0f;
    for (auto it = markers.cbegin(); it != markers.cend(); ++it) {
        if (it.key() < pos - gap) {
            found = it.key();
        } else {
            break;
        }
    }
    return found;
}
} // namespace SongMarkers
