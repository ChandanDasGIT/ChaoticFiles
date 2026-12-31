#include "exposureguard.h"

#include <QExposeEvent>
#include <QGuiApplication>
#include <QWindow>

ExposureGuard::ExposureGuard(QWindow* window)
    : QObject(window), m_window(window), m_drawnSize(window->isExposed() ? window->size() : QSize())
{
    window->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) catchUp();
    });
}

bool ExposureGuard::eventFilter(QObject* object, QEvent* event)
{
    if (object != m_window || event->type() != QEvent::Expose) return false;
    if (!m_window->isExposed()) {
        m_drawnSize = {};
        m_heldBack = false;
        return false;
    }
    const Qt::ApplicationState state = QGuiApplication::applicationState();
    // behind another window, but still seen, it only has to be drawn again for a new size
    const bool pointless = state == Qt::ApplicationSuspended || state == Qt::ApplicationHidden
                        || (state == Qt::ApplicationInactive && m_window->size() == m_drawnSize);
    m_heldBack = pointless;
    if (!pointless) m_drawnSize = m_window->size();
    return pointless;
}

void ExposureGuard::catchUp()
{
    if (!m_heldBack || !m_window->isExposed()) return;
    QExposeEvent event(QRect(QPoint(), m_window->size()));
    QCoreApplication::sendEvent(m_window, &event);
}
