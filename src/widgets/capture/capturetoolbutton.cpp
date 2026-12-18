// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturetoolbutton.h"
#include "tools/capturetool.h"
#include "tools/toolfactory.h"
#include "utils/confighandler.h"
#include "utils/liquidglasstheme.h"

#include <QApplication>
#include <QIcon>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QToolTip>

CaptureToolButton::CaptureToolButton(const CaptureTool::Type t, QWidget* parent)
  : CaptureButton(parent)
  , m_buttonType(t)
  , m_tool(nullptr)
  , m_emergeAnimation(nullptr)
{
    initButton();
    updateIcon();
}

CaptureToolButton::~CaptureToolButton()
{
    delete m_tool;
    delete m_emergeAnimation;
}

void CaptureToolButton::initButton()
{
    if (m_tool) {
        delete m_tool;
        m_tool = nullptr;
    }
    m_tool = ToolFactory().CreateTool(m_buttonType, this);

    setFixedSize(30, 30);
    setCursor(Qt::PointingHandCursor);

    // Set a tooltip showing a shortcut in parentheses (if there is a shortcut)
    QString tooltip = m_tool->description();
    QString shortcut =
      ConfigHandler().shortcut(QVariant::fromValue(m_buttonType).toString());
    if (m_buttonType == CaptureTool::TYPE_COPY &&
        ConfigHandler().copyOnDoubleClick()) {
        tooltip += QStringLiteral(" (%1双击)")
                     .arg(shortcut.isEmpty() ? QString() : shortcut + " / ");
    } else if (!shortcut.isEmpty()) {
        tooltip += QStringLiteral(" (%1)").arg(shortcut);
    }
    tooltip.replace("Return", "Enter");
    setToolTip(tooltip);

    applyButtonStyle();
}

void CaptureToolButton::updateIcon()
{
    setIcon(icon());
    setIconSize(QSize(18, 18));
}

void CaptureToolButton::applyButtonStyle()
{
    const auto pal = LiquidGlass::currentPalette();
    const QString hoverBg = pal.hoverBg.name(QColor::HexArgb);
    const QString pressBg = pal.pressedBg.name(QColor::HexArgb);
    const QString selBg = pal.accentSoft.name(QColor::HexArgb);
    const QString selBorder = pal.accent.name();

    if (m_selected) {
        setStyleSheet(QStringLiteral(
          "CaptureToolButton {"
          "  border: 1px solid %1;"
          "  border-radius: 8px;"
          "  padding: 0;"
          "  background-color: %2;"
          "}"
          "CaptureToolButton:hover {"
          "  background-color: %3;"
          "}")
          .arg(selBorder, selBg, pressBg));
    } else {
        setStyleSheet(QStringLiteral(
          "CaptureToolButton {"
          "  border: 1px solid transparent;"
          "  border-radius: 8px;"
          "  padding: 0;"
          "  background-color: transparent;"
          "}"
          "CaptureToolButton:hover {"
          "  background-color: %1;"
          "}"
          "CaptureToolButton:pressed {"
          "  background-color: %2;"
          "}")
          .arg(hoverBg, pressBg));
    }
}

const QList<CaptureTool::Type>& CaptureToolButton::getIterableButtonTypes()
{
    return iterableButtonTypes;
}

QIcon CaptureToolButton::icon() const
{
    return m_tool->icon(
      LiquidGlass::isDarkTheme() ? QColor(0x18, 0x1D, 0x28)
                                 : QColor(Qt::white),
      true);
}

void CaptureToolButton::mousePressEvent(QMouseEvent* e)
{
    activateWindow();
    if (e->button() == Qt::LeftButton) {
        emit pressedButtonLeftClick(this);
        emit pressed();
    } else if (e->button() == Qt::RightButton) {
        emit pressedButtonRightClick(this);
        emit pressed();
    }
}

void CaptureToolButton::animatedShow()
{
    if (!isVisible()) {
        show();
        updateIcon();
    }
}

CaptureTool* CaptureToolButton::tool() const
{
    return m_tool;
}

void CaptureToolButton::setSelected(bool selected)
{
    if (m_selected != selected) {
        m_selected = selected;
        applyButtonStyle();
    }
}

void CaptureToolButton::setColor(const QColor& c)
{
    m_mainColor = c;
    // Compatibility bridge: CaptureWidget calls setColor(m_contrastUiColor)
    // when selecting a tool button and setColor(m_uiColor) when unchecking.
    const bool isContrast = (c == ConfigHandler().contrastUiColor());
    setSelected(isContrast);
    updateIcon();
}

QColor CaptureToolButton::m_mainColor;

static std::map<CaptureTool::Type, int> buttonTypeOrder
{
    { CaptureTool::TYPE_SELECTION, 0 },
    { CaptureTool::TYPE_CIRCLE, 1 },
    { CaptureTool::TYPE_PENCIL, 2 },
    { CaptureTool::TYPE_ARROW, 3 },
    { CaptureTool::TYPE_DRAWER, 4 },
    { CaptureTool::TYPE_TEXT, 5 },
    { CaptureTool::TYPE_CIRCLECOUNT, 6 },
    { CaptureTool::TYPE_PIXELATE, 7 },
    { CaptureTool::TYPE_MARKER, 8 },
    { CaptureTool::TYPE_RECTANGLE, 9 },
    { CaptureTool::TYPE_INVERT, 10 },
    { CaptureTool::TYPE_MOVESELECTION, 11 },
    { CaptureTool::TYPE_UNDO, 12 },
    { CaptureTool::TYPE_REDO, 13 },
    { CaptureTool::TYPE_PIN, 14 },
    { CaptureTool::TYPE_SAVE, 15 },
    { CaptureTool::TYPE_EXIT, 16 },
    { CaptureTool::TYPE_COPY, 17 },
#ifdef ENABLE_IMGUR
    { CaptureTool::TYPE_IMAGEUPLOADER, 18 },
#endif
    { CaptureTool::TYPE_ACCEPT, 19 },
#if !defined(Q_OS_MACOS)
    { CaptureTool::TYPE_OPEN_APP, 20 },
#endif
    { CaptureTool::TYPE_SIZEINCREASE, 21 },
    { CaptureTool::TYPE_SIZEDECREASE, 22 },
};

int CaptureToolButton::getPriorityByButton(CaptureTool::Type b)
{
    auto it = buttonTypeOrder.find(b);
    return it == buttonTypeOrder.cend() ? (int)buttonTypeOrder.size()
                                        : it->second;
}

QList<CaptureTool::Type> CaptureToolButton::iterableButtonTypes = {
    CaptureTool::TYPE_SELECTION,     CaptureTool::TYPE_CIRCLE,
    CaptureTool::TYPE_PENCIL,        CaptureTool::TYPE_ARROW,
    CaptureTool::TYPE_DRAWER,        CaptureTool::TYPE_TEXT,
    CaptureTool::TYPE_CIRCLECOUNT,   CaptureTool::TYPE_PIXELATE,
    CaptureTool::TYPE_MARKER,        CaptureTool::TYPE_RECTANGLE,
    CaptureTool::TYPE_INVERT,        CaptureTool::TYPE_MOVESELECTION,
    CaptureTool::TYPE_UNDO,          CaptureTool::TYPE_REDO,
    CaptureTool::TYPE_PIN,           CaptureTool::TYPE_SAVE,
    CaptureTool::TYPE_EXIT,          CaptureTool::TYPE_COPY,
#ifdef ENABLE_IMGUR
    CaptureTool::TYPE_IMAGEUPLOADER,
#endif
#if !defined(Q_OS_MACOS)
    CaptureTool::TYPE_OPEN_APP,
#endif
    CaptureTool::TYPE_SIZEINCREASE,  CaptureTool::TYPE_SIZEDECREASE,
    CaptureTool::TYPE_ACCEPT,
};
