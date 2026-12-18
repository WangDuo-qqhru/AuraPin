// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturebutton.h"

CaptureButton::CaptureButton(QWidget* parent)
  : QPushButton(parent)
{
    init();
}

CaptureButton::CaptureButton(const QString& text, QWidget* parent)
  : QPushButton(text, parent)
{
    init();
}

CaptureButton::CaptureButton(const QIcon& icon,
                             const QString& text,
                             QWidget* parent)
  : QPushButton(icon, text, parent)
{
    init();
}

void CaptureButton::init()
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
}

QString CaptureButton::globalStyleSheet()
{
    return QString();
}

QString CaptureButton::styleSheet() const
{
    return QStringLiteral(
      "CaptureButton {"
      "  border: none;"
      "  border-radius: 6px;"
      "  padding: 2px;"
      "  background-color: transparent;"
      "}"
      "CaptureButton:hover {"
      "  background-color: #EEF2F7;"
      "}"
      "CaptureButton:pressed {"
      "  background-color: #DCE7F8;"
      "}");
}

void CaptureButton::setColor(const QColor& c)
{
    m_mainColor = c;
    setStyleSheet(styleSheet());
}

QColor CaptureButton::m_mainColor;
