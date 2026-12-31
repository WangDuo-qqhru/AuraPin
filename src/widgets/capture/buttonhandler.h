// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "capturetoolbutton.h"
#include <QFrame>
#include <QObject>
#include <QRect>
#include <QVector>

class CaptureToolButton;
class QPoint;
class QPushButton;
class QWidget;

class ButtonHandler : public QObject
{
    Q_OBJECT
public:
    ButtonHandler(const QVector<CaptureToolButton*>&,
                  QObject* parent = nullptr);
    explicit ButtonHandler(QObject* parent = nullptr);

    void hideSectionUnderMouse(const QPoint& p);

    bool isVisible() const;
    bool buttonsAreInside() const;
    size_t size() const;

    void setButtons(const QVector<CaptureToolButton*>&);
    bool contains(const QPoint& p) const;
    void updateScreenRegions(const QVector<QRect>& rects);
    void updateScreenRegions(const QRect& rect);

    QRect toolbarGeometry() const;
    bool isPlacedAboveSelection() const { return m_placedAbove; }
    QWidget* toolbarWidget() const;
    void setGlassBackdrop(const QPixmap& blurred, const QSize& canvasSize);

signals:
    void toolbarPositionUpdated(const QRect& toolbarRect, bool placedAbove);
    void ocrButtonClicked();
    void longCaptureButtonClicked();
    void recordButtonClicked();
    void beautifyButtonClicked();
    void lanSendButtonClicked();

public slots:
    void updatePosition(const QRect& selection);
    void hide();
    void show();

private:
    QRect intersectWithAreas(const QRect& rect);
    void init();
    void rebuildToolbarLayout();

    QWidget* m_parentWidget{ nullptr };
    QFrame* m_toolbar{ nullptr };
    QPixmap m_blurredBackdrop;
    QSize m_canvasSize;
    QPushButton* m_ocrBtn{ nullptr };
    QPushButton* m_longCaptureBtn{ nullptr };
    QPushButton* m_recordBtn{ nullptr };
    QPushButton* m_beautifyBtn{ nullptr };
    QPushButton* m_lanSendBtn{ nullptr };
    QVector<CaptureToolButton*> m_vectorButtons;
    QVector<QFrame*> m_separators;
    QVector<QRect> m_screenRegions;
    QRect m_selection;

    bool m_buttonsAreInside{ false };
    bool m_placedAbove{ false };
};
