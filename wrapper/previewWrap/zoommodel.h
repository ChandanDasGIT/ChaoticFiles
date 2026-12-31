#pragma once
#include "preview/zoom.h"

#include <QObject>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSizeF>
#include <QtQml/qqmlregistration.h>

// The zoom of one picture or PDF (ZoomModel in QML). Every change answers with the view's new offset.
class ZoomModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(double level READ level NOTIFY levelChanged)
    Q_PROPERTY(bool zoomed READ zoomed NOTIFY levelChanged)
    Q_PROPERTY(QSizeF view MEMBER m_view NOTIFY viewChanged)
    Q_PROPERTY(QSizeF content MEMBER m_content NOTIFY viewChanged)
    Q_PROPERTY(bool endless MEMBER m_endless NOTIFY viewChanged)          // up and down it is a list
    Q_PROPERTY(QSizeF extent READ extent NOTIFY extentChanged)

public:
    explicit ZoomModel(QObject* parent = nullptr);

    double level() const { return m_zoom.level(); }
    bool zoomed() const { return m_zoom.zoomed(); }
    QSizeF extent() const;

    Q_INVOKABLE QPointF by(double factor, QPointF point, QPointF offset);
    Q_INVOKABLE QPointF step(double steps, QPointF point, QPointF offset);
    Q_INVOKABLE QPointF toggle(QPointF point, QPointF offset);
    Q_INVOKABLE QPointF reset(QPointF point, QPointF offset);
    Q_INVOKABLE QRect part(QRectF page, QRectF view, double scale) const;
    Q_INVOKABLE QSize sharpSize(QSize original, QSize shown, bool vector) const;

signals:
    void levelChanged();
    void viewChanged();
    void extentChanged();

private:
    QPointF changed(double from, QPointF point, QPointF offset);

    Zoom m_zoom;
    QSizeF m_view;
    QSizeF m_content;
    bool m_endless = false;
};
