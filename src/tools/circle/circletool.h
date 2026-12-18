// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "tools/abstracttwopointtool.h"

class CircleTool : public AbstractTwoPointTool
{
    Q_OBJECT
public:
    explicit CircleTool(QObject* parent = nullptr);

    QIcon icon(const QColor& background, bool inEditor) const override;
    QString name() const override;
    QString description() const override;

    CaptureTool* copy(QObject* parent = nullptr) override;
    void process(QPainter& painter, const QPixmap& pixmap) override;
    void setFilled(bool filled) { m_filled = filled; }
    bool isFilled() const { return m_filled; }

protected:
    CaptureTool::Type type() const override;

public slots:
    void pressed(CaptureContext& context) override;
    void drawStart(const CaptureContext& context) override;

private:
    bool m_filled{ false };
};
