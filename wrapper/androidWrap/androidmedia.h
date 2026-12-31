#pragma once
#include "preview/pdfpages.h"

#include <QImage>
#include <QRect>
#include <QString>

#include <functional>

// Android only: PDF pages, video pictures and covers, read by Android itself (MediaReader.java).
namespace AndroidMedia {

PdfFile pdf(const QString& path);
QImage pdfPage(const QString& path, int page, const QSize& size);
QImage pdfPart(const QString& path, int page, const QSize& size, const QRect& part);
QImage videoFrame(const QString& path, int size, std::function<bool()> cancelled);
QImage cover(const QString& path);

} // namespace AndroidMedia
