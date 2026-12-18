// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "beautifyrenderer.h"

#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QLabel;
class QPushButton;
class QSlider;

namespace BeautifyInternal {
class PreviewCanvas;
}

class BeautifyDialog : public QWidget
{
    Q_OBJECT
public:
    explicit BeautifyDialog(const QPixmap& sourcePixmap,
                            QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void setupUi();
    void loadPreferences();
    void savePreferences() const;
    void refreshPreview();
    void updatePresetCards();

    void onCopyClicked();
    void onPinClicked();
    void onSaveClicked();

    QImage m_sourceImage;
    BeautifyOptions m_options;
    QImage m_renderedImage;

    QWidget* m_headerBar{ nullptr };
    BeautifyInternal::PreviewCanvas* m_canvas{ nullptr };
    QLabel* m_sizeInfoLabel{ nullptr };

    struct PresetBtnItem
    {
        BeautifyPreset preset;
        QPushButton* btn{ nullptr };
    };
    QVector<PresetBtnItem> m_presetBtns;

    QSlider* m_paddingSlider{ nullptr };
    QLabel* m_paddingValLabel{ nullptr };
    QSlider* m_radiusSlider{ nullptr };
    QLabel* m_radiusValLabel{ nullptr };
    QSlider* m_shadowSlider{ nullptr };
    QLabel* m_shadowValLabel{ nullptr };
    QCheckBox* m_shadowCheck{ nullptr };
    QCheckBox* m_windowFrameCheck{ nullptr };

    bool m_loadingPrefs{ false };
    bool m_draggingWindow{ false };
    QPoint m_dragOffset;
};
