// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "tools/capturetool.h"

#include <QCheckBox>
#include <QColor>
#include <QFrame>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QSize>
#include <QVector>

class ToolPropertyBar : public QFrame
{
    Q_OBJECT
public:
    explicit ToolPropertyBar(QWidget* parent = nullptr);

    void setGlassBackdrop(const QPixmap& blurred, const QSize& canvasSize);
    void syncState(CaptureTool::Type activeType,
                   bool shapeFilled,
                   int size,
                   const QColor& color);
    void reposition(const QRect& toolbarRect,
                    bool mainToolbarAbove,
                    const QRect& bounds);

protected:
    void paintEvent(QPaintEvent*) override;

signals:
    void shapeSwitchRequested(CaptureTool::Type targetType, bool filled);
    void fillChanged(bool filled);
    void toolSizeRequested(int newSize);
    void colorRequested(const QColor& color);
    void moreColorsRequested(const QPoint& anchorPos);

private:
    bool isShapeTool(CaptureTool::Type t) const;
    bool isDrawingTool(CaptureTool::Type t) const;
    void updateColorButtons();
    void updateShapeButtons();

    CaptureTool::Type m_activeType{ CaptureTool::NONE };
    bool m_shapeFilled{ false };
    int m_toolSize{ 3 };
    QColor m_color{ Qt::red };

    QWidget* m_shapeSection{ nullptr };
    QPushButton* m_rectBtn{ nullptr };
    QPushButton* m_circleBtn{ nullptr };
    QCheckBox* m_fillCheck{ nullptr };

    QPushButton* m_decBtn{ nullptr };
    QLabel* m_sizeLabel{ nullptr };
    QPushButton* m_incBtn{ nullptr };

    struct Swatch
    {
        QColor color;
        QPushButton* btn;
    };
    QVector<Swatch> m_swatches;
    QPushButton* m_moreColorBtn{ nullptr };
    QPixmap m_blurredBackdrop;
    QSize m_canvasSize;
};
