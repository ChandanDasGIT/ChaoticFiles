#pragma once
#include "preview/pdfpages.h"

#include <QImage>
#include <QString>

// Android only: PDF pages, video pictures and covers, read by Android itself (MediaReader.java).
namespace AndroidMedia {

PdfFile pdf(const QString& path);
QImage pdfPage(const QString& path, int page, const QSize& size);
QImage videoFrame(const QString& path, int size);
QImage cover(const QString& path);

} // namespace AndroidMedia
