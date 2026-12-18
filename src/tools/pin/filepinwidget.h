// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPoint>
#include <QStringList>
#include <QWidget>

class QFrame;
class QLabel;

class FilePinWidget : public QWidget
{
    Q_OBJECT
public:
    explicit FilePinWidget(const QStringList& filePaths,
                           QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private slots:
    void showContextMenu(const QPoint& pos);

private:
    void updateCardBorder(bool hovered);
    void openPrimaryFile();
    void revealInExplorer();
    void copyFilesToClipboard();

    QStringList m_filePaths;
    qreal m_opacity{ 1.0 };
    QFrame* m_card{ nullptr };
    QLabel* m_iconLabel{ nullptr };
    QPoint m_iconDragStart;
};
