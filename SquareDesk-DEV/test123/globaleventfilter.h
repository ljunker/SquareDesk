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

#ifndef GLOBALEVENTFILTER_H
#define GLOBALEVENTFILTER_H

#include <QObject>
#include <QEvent>

// Forward declaration
namespace Ui {
    class MainWindow;
}
class MainWindow;

class GlobalEventFilter: public QObject
{

public:
    GlobalEventFilter(Ui::MainWindow *ui1)
    {
        ui = ui1;
    }
    Ui::MainWindow *ui;
    bool eventFilter(QObject *Object, QEvent *Event);

private:
    bool handleOptionAndShiftKeys(QObject *Object, QEvent *Event, bool &result);
    bool handleKeyRelease(QObject *Object, QEvent *Event);
    bool handleKeyPress(QObject *Object, QEvent *Event);
    bool handleSDTabKeyPress(QObject *Object, QEvent *Event, MainWindow *maybeMainWindow);
    bool keyGoesToMainWindow(int theKey, MainWindow *maybeMainWindow);
    void moveFocusToNextDancerNameField();
};

#endif // GLOBALEVENTFILTER_H