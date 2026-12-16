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

// Markers in a song (issue #38): positions the caller can jump between with the
//   Previous/Next Marker keys, toggled on and off at the current position.
//
// Positions are fractions of the song length (0.0 to 1.0), as stored in the markers table.

#ifndef SONGMARKERS_H
#define SONGMARKERS_H

#include <QMap>

// Keys are the marker positions (kept sorted by QMap).  The values are not used.
typedef QMap<float, int> markerSet;

namespace SongMarkers {
// Positions closer together than this are the same marker (0.001 is 0.3 s in a 5 min song).
constexpr float kDefaultTolerance = 0.001f;

// Returns the marker within tolerance of pos, or -1 if there is none.
float nearby(const markerSet &markers, float pos, float tolerance = kDefaultTolerance);

// Adds a marker at pos, or removes the markers within tolerance of it.  Returns true if a
//   marker was added, false if one was removed.
bool toggle(markerSet &markers, float pos, float tolerance = kDefaultTolerance);

// The first marker after pos (further than gap away), or -1 if there is none.
float next(const markerSet &markers, float pos, float gap = kDefaultTolerance);

// The last marker before pos (further than gap away), or -1 if there is none.  Pass a gap of a
//   second or so, so that pressing Previous just after a marker goes to the one before it.
float previous(const markerSet &markers, float pos, float gap = kDefaultTolerance);
} // namespace SongMarkers

#endif // SONGMARKERS_H
