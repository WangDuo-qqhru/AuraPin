// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPixmap>
#include <QPushButton>
#include <QRect>
#include <QSize>
#include <QWidget>

class SideQuickBar : public QWidget
{
    Q_OBJECT
public:
    explicit SideQuickBar(QWidget* parent = nullptr);

    void setGlassBackdrop(const QPixmap& blurred, const QSize& canvasSize);
    void setCursorIncluded(bool included);
    void updatePosition(const QRect& selection, const QRect& bounds);

signals:
    void autoFitClicked();
    void selectAllClicked();
    void toggleCursorClicked();
    void reselectClicked();

private:
    QPushButton* makeCircleButton(const QString& tooltip);
    void refreshIcons();

    QPushButton* m_autoFitBtn{ nullptr };
    QPushButton* m_fullScreenBtn{ nullptr };
    QPushButton* m_cursorBtn{ nullptr };
    QPushButton* m_reselectBtn{ nullptr };
    bool m_cursorIncluded{ false };
    QPixmap m_blurredBackdrop;
    QSize m_canvasSize;
};
