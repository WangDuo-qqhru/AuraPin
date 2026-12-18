// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QWidget>

class QFrame;
class QLabel;
class QTimer;

class ColorPinWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ColorPinWidget(const QColor& color, QWidget* parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private slots:
    void showContextMenu(const QPoint& pos);

private:
    void copyValueWithFeedback(const QString& text);
    void updateCardBorder(bool hovered);

    QColor m_color;
    qreal m_opacity{ 1.0 };
    QFrame* m_card{ nullptr };
    QLabel* m_feedbackLabel{ nullptr };
    QTimer* m_feedbackTimer{ nullptr };
};
