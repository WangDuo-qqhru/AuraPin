// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QWidget>

class QFrame;
class QPlainTextEdit;
class QLabel;

class TextPinWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TextPinWidget(const QString& text, QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private slots:
    void showContextMenu(const QPoint& pos);

private:
    void updateCardBorder(bool hovered);
    void applyFontSize(int pt);

    qreal m_opacity{ 1.0 };
    int m_fontPointSize{ 11 };
    QFrame* m_card{ nullptr };
    QWidget* m_header{ nullptr };
    QPlainTextEdit* m_editor{ nullptr };
};
