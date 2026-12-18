// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QString>
#include <QTimer>
#include <QWidget>

class QPropertyAnimation;

class GlassToast : public QWidget
{
    Q_OBJECT
public:
    enum class Level
    {
        Info = 0,
        Success,
        Warning
    };

    static void showMessage(const QString& text,
                            Level level = Level::Success,
                            int durationMs = 1500);
    static bool isEnabled();
    static void setEnabled(bool enabled);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    explicit GlassToast(QWidget* parent = nullptr);
    void present(const QString& text, Level level, int durationMs);
    void positionOnActiveScreen();

    QString m_text;
    Level m_level{ Level::Success };
    QTimer m_holdTimer;
    QTimer m_destroyTimer;
    QPropertyAnimation* m_fadeAnim{ nullptr };
    bool m_fadingOut{ false };
};
