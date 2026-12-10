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

// Apple Music exists only on macOS (mainwindow_applemusic.mm reads it through the ITLibrary
//   framework).  Elsewhere there is no library to read, so the Apple Music playlists and
//   preferences simply come up empty.

#include "mainwindow_applemusic.h"

std::vector<PlaylistTrack> readAllPlaylists(std::string &errorOut)
{
    errorOut = "Apple Music is only available on macOS.";
    return {};
}
