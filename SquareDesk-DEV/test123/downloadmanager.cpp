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

#include "downloadmanager.h"

#include <QDateTime>
#include <QSettings>
#include <QTimer>

Downloader::Downloader(QObject *parent) :
    QObject(parent)
{
    networkReply = 0;
}

void Downloader::doDownload(QUrl url, QString d, bool conditional)
{
    destPath = d;
    conditionalDownload = conditional;
    QNetworkRequest req(url);

    if (conditional && QFile::exists(destPath)) {
        QSettings meta(metaPath(), QSettings::IniFormat);
        const QDateTime expires = meta.value("expires").toDateTime();
        if (expires.isValid() && expires > QDateTime::currentDateTimeUtc()) {
            // still fresh: nothing to fetch (asynchronously, like a real download)
            QTimer::singleShot(0, this, [this]() { emit downloadFinished(); });
            return;
        }
        const QString etag = meta.value("etag").toString();
        const QString lastModified = meta.value("lastModified").toString();
        if (!etag.isEmpty()) {
            req.setRawHeader("If-None-Match", etag.toLatin1());
        }
        if (!lastModified.isEmpty()) {
            req.setRawHeader("If-Modified-Since", lastModified.toLatin1());
        }
    }

    manager = new QNetworkAccessManager(this);
    connect(manager, SIGNAL(finished(QNetworkReply*)), this,SLOT(replyFinished(QNetworkReply*)));
    networkReply = manager->get(req);
}

void Downloader::abortTransfer() {
    // abort the transfer in progress...
    if (networkReply) {
        networkReply->abort();
    }
}

void Downloader::replyFinished(QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error()) {
    } else {
        if (status != 304) {  // 304 Not Modified: the copy we have is still current
            QFile file(destPath);
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {  // delete, if it already exists
                file.write(reply->readAll());
                file.flush();
                file.close();
            }
        }
        if (conditionalDownload) {
            QSettings meta(metaPath(), QSettings::IniFormat);
            if (reply->hasRawHeader("ETag")) {
                meta.setValue("etag", QString::fromLatin1(reply->rawHeader("ETag")));
            }
            if (reply->hasRawHeader("Last-Modified")) {
                meta.setValue("lastModified", QString::fromLatin1(reply->rawHeader("Last-Modified")));
            }
            const QDateTime expires = QDateTime::fromString(QString::fromLatin1(reply->rawHeader("Expires")), Qt::RFC2822Date);
            meta.setValue("expires", expires.isValid() ? QVariant(expires.toUTC()) : QVariant());
        }
    }

    reply->deleteLater();
    manager->deleteLater();
    emit downloadFinished();
}
