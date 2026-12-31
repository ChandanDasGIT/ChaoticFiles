#pragma once
#include <QObject>
#ifndef Q_OS_ANDROID
#include <QDBusVariant>
#endif

// Whether the desktop prefers dark. Qt can't tell on every desktop (on Hyprland it says "unknown"), so this
// asks the freedesktop settings portal first, and listens for changes. Without a portal, Qt's answer is used.
class SystemTheme : public QObject {
    Q_OBJECT

public:
    explicit SystemTheme(QObject* parent = nullptr);

    bool isDark() const { return m_dark; }

signals:
    void changed();

#ifndef Q_OS_ANDROID
private slots:
    void settingChanged(const QString& group, const QString& key, const QDBusVariant& value);

private:
    void applyPortalValue(const QVariant& value);
#endif

private:
    void applyQtValue();
    void setDark(bool dark);

    bool m_dark = true;
    bool m_portalAnswered = false;
};
