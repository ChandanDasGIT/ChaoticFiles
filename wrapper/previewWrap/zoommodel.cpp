#include "zoommodel.h"

ZoomModel::ZoomModel(QObject* parent)
    : QObject(parent)
{
    connect(this, &ZoomModel::levelChanged, this, &ZoomModel::extentChanged);
    connect(this, &ZoomModel::viewChanged, this, &ZoomModel::extentChanged);
}

QSizeF ZoomModel::extent() const
{
    return {Zoom::extent(m_content.width(), m_view.width(), level()), Zoom::extent(m_content.height(), m_view.height(), level())};
}

QPointF ZoomModel::changed(double from, QPointF point, QPointF offset)
{
    emit levelChanged();
    return {Zoom::offset({offset.x(), m_view.width(), m_content.width(), false}, point.x(), from, level()),
            Zoom::offset({offset.y(), m_view.height(), m_content.height(), m_endless}, point.y(), from, level())};
}

QPointF ZoomModel::by(double factor, QPointF point, QPointF offset)
{
    const double from = level();
    m_zoom.by(factor);
    return changed(from, point, offset);
}

QPointF ZoomModel::step(double steps, QPointF point, QPointF offset)
{
    const double from = level();
    m_zoom.step(steps);
    return changed(from, point, offset);
}

QPointF ZoomModel::toggle(QPointF point, QPointF offset)
{
    const double from = level();
    m_zoom.toggle();
    return changed(from, point, offset);
}

QPointF ZoomModel::reset(QPointF point, QPointF offset)
{
    const double from = level();
    m_zoom.reset();
    return changed(from, point, offset);
}

QRect ZoomModel::part(QRectF page, QRectF view, double scale) const
{
    const PixelSpan across = Zoom::part(page.x(), page.width(), view.x(), view.width(), scale);
    const PixelSpan down = Zoom::part(page.y(), page.height(), view.y(), view.height(), scale);
    return {across.start, down.start, across.length, down.length};
}

QSize ZoomModel::sharpSize(QSize original, QSize shown, bool vector) const
{
    const PixelSize size = Zoom::sharpSize({original.width(), original.height()}, {shown.width(), shown.height()}, vector);
    return {size.width, size.height};
}
