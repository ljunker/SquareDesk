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

#include "dancepaths.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

namespace DancePaths {
QString danceDir(const QString &musicRoot, const QString &dance)
{
    return musicRoot + "/sd/dances/" + dance;
}

QString frameFileName(int frameNumber, const QString &name, bool central)
{
    return QString("%1%2-%3.txt").arg(central ? "F" : "f").arg(frameNumber).arg(name);
}

QString frameFilePath(const QString &musicRoot, const QString &dance, int frameNumber, const QString &name, bool central)
{
    return danceDir(musicRoot, dance) + "/" + frameFileName(frameNumber, name, central);
}

QString deletedFilePath(const QString &musicRoot, const QString &dance)
{
    return danceDir(musicRoot, dance) + "/deleted.txt";
}

QString sequencesUsedPath(const QString &musicRoot, const QString &dance)
{
    return danceDir(musicRoot, dance) + "/sequenceUsed.csv";
}

QStringList parseFrameFileName(const QString &fileName)
{
    static const QRegularExpression re("^([fF])([1-9])-(.+)\\.txt$");
    const QRegularExpressionMatch m = re.match(fileName);
    if (!m.hasMatch()) {
        return {};
    }
    return {m.captured(2), m.captured(3), m.captured(1) == "F" ? QStringLiteral("central") : QStringLiteral("sidebar")};
}

bool ensureSequencesUsedFile(const QString &path)
{
    if (QFileInfo::exists(path)) {
        return true;
    }
    QFile file(path);
    if (!file.open(QFile::WriteOnly | QFile::Append)) {
        return false;
    }
    QTextStream out(&file);
    out << "datetime,userID,sequenceID,status,reason\n";
    return true;
}

QString sequencesUsedLine(const QString &utcIsoTime, const QString &author, const QString &sequenceID,
                          SequenceStatus status, const QString &reason)
{
    QString r = reason.simplified();
    r.replace(',', ';');
    if (r.isEmpty()) {
        r = "NA";
    }
    return QString("%1,%2,%3,%4,%5\n").arg(utcIsoTime, author, sequenceID, statusToString(status), r);
}

SequenceStatus statusFromString(const QString &s, bool *ok)
{
    if (ok != nullptr) {
        *ok = true;
    }
    if (s == "GOOD") {
        return Good;
    }
    if (s == "BAD") {
        return Bad;
    }
    if (s != "UNRATED" && ok != nullptr) {
        *ok = false;
    }
    return Unrated;
}

QString statusToString(SequenceStatus status)
{
    switch (status) {
        case Good:
            return QStringLiteral("GOOD");
        case Bad:
            return QStringLiteral("BAD");
        case Unrated:
            break;
    }
    return QStringLiteral("UNRATED");
}

QList<QPair<QString, QString>> badReasons()
{
    return {
        {"NA", "No reason given"},
        {"FLOW", "Bad body flow"},
        {"HARD", "Too hard for the floor"},
        {"EASY", "Too easy / boring"},
        {"LONG", "Too long"},
        {"BROKE", "Floor broke down"},
        {"WRONG", "Wrong resolve / does not work"},
    };
}

QStringList frameLineToCalls(const QString &line)
{
    QString l = line;
    l.replace(QRegularExpression(",$"), "");
    if (l.trimmed().startsWith('(')) {
        return {l};
    }

    QStringList calls;
    for (QString call : l.split(" & ", Qt::SkipEmptyParts)) {
        call = call.trimmed();
        call.replace(QRegularExpression("^heads\\b", QRegularExpression::CaseInsensitiveOption), "HEADS");
        call.replace(QRegularExpression("^sides\\b", QRegularExpression::CaseInsensitiveOption), "SIDES");
        call.replace(QRegularExpression("^all ", QRegularExpression::CaseInsensitiveOption), "ALL ");
        call.replace(QRegularExpression("^centers\\b", QRegularExpression::CaseInsensitiveOption), "CENTERS");
        call.replace(QRegularExpression("^ends\\b", QRegularExpression::CaseInsensitiveOption), "ENDS");
        if (!call.isEmpty()) {
            calls.append(call);
        }
    }
    return calls;
}
} // namespace DancePaths
