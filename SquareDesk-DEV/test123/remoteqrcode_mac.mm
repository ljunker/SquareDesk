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

#include "remoteqrcode.h"

#import <CoreImage/CoreImage.h>
#import <Foundation/Foundation.h>

QImage makeQrCode(const QString &text)
{
    @autoreleasepool {
        CIFilter *filter = [CIFilter filterWithName:@"CIQRCodeGenerator"];
        if (!filter) {
            return {};
        }
        const QByteArray utf8 = text.toUtf8();
        [filter setValue:[NSData dataWithBytes:utf8.constData() length:static_cast<NSUInteger>(utf8.size())]
                  forKey:@"inputMessage"];
        [filter setValue:@"M" forKey:@"inputCorrectionLevel"];
        CIImage *output = filter.outputImage; // one unit per module
        if (!output) {
            return {};
        }

        const CGRect extent = output.extent;
        const int width = static_cast<int>(extent.size.width);
        const int height = static_cast<int>(extent.size.height);
        CIContext *context = [CIContext contextWithOptions:nil];
        CGImageRef cgImage = [context createCGImage:output fromRect:extent];
        if (!cgImage) {
            return {};
        }

        // Draw it into the QImage's own buffer: 32-bit, byte order matching Format_RGB32.
        QImage image(width, height, QImage::Format_RGB32);
        image.fill(Qt::white);
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef bitmap = CGBitmapContextCreate(image.bits(), static_cast<size_t>(width),
                                                    static_cast<size_t>(height), 8,
                                                    static_cast<size_t>(image.bytesPerLine()), space,
                                                    kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
        if (bitmap) {
            CGContextSetInterpolationQuality(bitmap, kCGInterpolationNone);
            CGContextDrawImage(bitmap, CGRectMake(0, 0, width, height), cgImage);
            CGContextRelease(bitmap);
        }
        CGColorSpaceRelease(space);
        CGImageRelease(cgImage);
        return bitmap ? image : QImage();
    }
}
