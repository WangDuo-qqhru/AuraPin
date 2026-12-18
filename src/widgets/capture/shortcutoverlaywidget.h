// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPair>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QVector>
#include <QWidget>

class ShortcutOverlayWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ShortcutOverlayWidget(QWidget* parent = nullptr);

    void setGlassBackdrop(const QPixmap& blurred, const QSize& canvasSize);
    void repositionInParent();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QVector<QPair<QString, QString>> m_rows;
    QString m_helpKeyLabel;
    QPixmap m_blurredBackdrop;
    QSize m_canvasSize;
};
