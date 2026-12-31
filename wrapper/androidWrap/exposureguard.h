#pragma once
#include <QObject>
#include <QSize>

class QWindow;

// Android only. Qt draws a frame when Android has just taken the surface away, and another before it is back, which
// both fail. This holds back the events that ask for them, and makes up for them once the app is in front again.
class ExposureGuard : public QObject {
public:
    explicit ExposureGuard(QWindow* window);

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    void catchUp();

    QWindow* m_window;
    QSize m_drawnSize;                     // empty while nothing of it is on screen
    bool m_heldBack = false;
};
