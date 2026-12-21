// Read a borrowed Windows Shell bitmap into an upright, owned Qt image.
#pragma once
#include <QImage>
#include <QtCore/qt_windows.h>

// Request top-down rows explicitly, regardless of the original DIB's row order.
inline QImage shellIconImage(HBITMAP bitmap) {
    BITMAP source{};
    if (!GetObjectW(bitmap, sizeof(source), &source)) return {};
    QImage image(source.bmWidth, qAbs(source.bmHeight), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) return {};

    BITMAPINFO info{};
    auto &header = info.bmiHeader;
    header.biSize = sizeof(header);
    header.biWidth = image.width();
    header.biHeight = -image.height();
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return {};
    const int rows = GetDIBits(dc, bitmap, 0, image.height(), image.bits(), &info, DIB_RGB_COLORS);
    DeleteDC(dc);
    if (rows != image.height()) return {};

    // Legacy bitmaps can leave every alpha byte zero even for opaque pixels.
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x)
            if (qAlpha(line[x])) return image;
    }
    image.reinterpretAsFormat(QImage::Format_RGB32);
    return image;
}
