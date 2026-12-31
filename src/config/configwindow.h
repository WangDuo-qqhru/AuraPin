// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "utils/liquidglasstheme.h"

#include <QColor>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QScrollArea;
class QSlider;
class QSpinBox;
class QStackedWidget;

class ConfigWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ConfigWindow(QWidget* parent = nullptr);
    ~ConfigWindow() override;

signals:
    void updateChildren();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void setupUi();
    void applyTheme();
    void updateColorSwatchStyles();
    void loadAllValues();
    void selectNavIndex(int index);
    QScrollArea* wrapInScrollArea(QWidget* content);

    QWidget* buildGeneralPage();
    QWidget* buildCapturePage();
    QWidget* buildAnnotationPage();
    QWidget* buildPinPage();
    QWidget* buildOcrPage();
    QWidget* buildLanSharePage();
    QWidget* buildAboutPage();

    QFrame* makeCard(const QString& tag,
                     const QString& title,
                     const QString& subtitle = QString());
    QWidget* makeSwitchRow(const QString& title,
                           const QString& desc,
                           QCheckBox** outCheck);

    QFrame* m_shell{ nullptr };
    QWidget* m_dragArea{ nullptr };
    QWidget* m_navPane{ nullptr };
    QLabel* m_telemetryLabel{ nullptr };
    QStackedWidget* m_stack{ nullptr };
    QVector<QScrollArea*> m_pageScrolls;
    QVector<QPushButton*> m_navButtons;
    QVector<QFrame*> m_cards;
    int m_activeNav{ 0 };
    int m_appliedThemeId{ -1 };

    bool m_dragging{ false };
    QPoint m_dragOffset;

    // Page 1: General & Appearance
    QCheckBox* m_startupCheck{ nullptr };
    QCheckBox* m_keepTrayCheck{ nullptr };
    QCheckBox* m_desktopNotifyCheck{ nullptr };
    QCheckBox* m_toastCheck{ nullptr };
    QLineEdit* m_savePathEdit{ nullptr };
    QCheckBox* m_fixedPathCheck{ nullptr };
    QComboBox* m_extCombo{ nullptr };
    QLineEdit* m_patternEdit{ nullptr };
    QLabel* m_patternPreviewLabel{ nullptr };

    // Page 2: Capture & Snap
    QSlider* m_opacitySlider{ nullptr };
    QLabel* m_opacityValueLabel{ nullptr };
    QCheckBox* m_magnifierCheck{ nullptr };
    QCheckBox* m_doubleClickCopyCheck{ nullptr };
    QCheckBox* m_showHelpCheck{ nullptr };
    QSpinBox* m_undoLimitSpin{ nullptr };

    // Page 3: Annotation Defaults
    QSlider* m_thicknessSlider{ nullptr };
    QLabel* m_thicknessValueLabel{ nullptr };
    QVector<QPair<QColor, QPushButton*>> m_drawSwatches;
    QVector<QPair<QColor, QPushButton*>> m_uiSwatches;
    QPushButton* m_customDrawColorBtn{ nullptr };
    QColor m_currentDrawColor;
    QColor m_currentUiColor;

    // Page 4: Pin Management
    QCheckBox* m_pinAntialiasCheck{ nullptr };
    QCheckBox* m_pinDoubleClickCheck{ nullptr };

    // Page 5: OCR
    QLabel* m_ocrStatusBadge{ nullptr };
    QLineEdit* m_ocrPathEdit{ nullptr };
    QComboBox* m_ocrLangCombo{ nullptr };
    QComboBox* m_ocrLayoutCombo{ nullptr };
    QCheckBox* m_ocrDirectCopyCheck{ nullptr };

    // Page 6: LAN Share
    QCheckBox* m_lanEnableCheck{ nullptr };
    QLabel* m_lanStatusBadge{ nullptr };
    QLineEdit* m_lanDeviceNameEdit{ nullptr };
    QComboBox* m_lanPolicyCombo{ nullptr };
    QLineEdit* m_lanPassphraseEdit{ nullptr };
    QListWidget* m_lanTrustedList{ nullptr };
    QLabel* m_lanTrustedEmptyLabel{ nullptr };

    // Page 7: Shortcuts & About
    struct AppShortcutRow
    {
        QString key;
        QString label;
        QWidget* rowWidget{ nullptr };
        QKeySequenceEdit* edit{ nullptr };
    };
    struct AppShortcutGroup
    {
        QFrame* card{ nullptr };
        QVector<AppShortcutRow> rows;
    };

    QLineEdit* m_shortcutSearchEdit{ nullptr };
    QLabel* m_appShortcutStatusLabel{ nullptr };
    QVector<AppShortcutGroup> m_shortcutGroups;

    QKeySequenceEdit* m_captureHotkeyEdit{ nullptr };
    QKeySequenceEdit* m_pinHotkeyEdit{ nullptr };
    QKeySequenceEdit* m_lanSendHotkeyEdit{ nullptr };
    QPushButton* m_applyHotkeyBtn{ nullptr };
    QString m_savedCaptureHotkey;
    QString m_savedPinHotkey;
    QString m_savedLanSendHotkey;
    QCheckBox* m_printScreenCheck{ nullptr };
    QCheckBox* m_disableWinSnippingCheck{ nullptr };
    QCheckBox* m_msScreenclipCheck{ nullptr };
    QLabel* m_hotkeyStatusLabel{ nullptr };
    QLabel* m_winIntegrationStatusLabel{ nullptr };
    QLabel* m_configPathLabel{ nullptr };
    QLabel* m_memoryStatusLabel{ nullptr };
    QLabel* m_subTitleLabel{ nullptr };

    void applyCustomHotkeys();
    void updateGlobalHotkeyDirtyState(bool updateStatusLabel = true);
    void onAppShortcutEdited(const QString& actionKey,
                             const QString& actionLabel,
                             QKeySequenceEdit* edit);
    void filterShortcutRows(const QString& query);
    void resetAllShortcuts();
    void refreshLanShareStatusAndPeers();
    void refreshMemoryStatusLabel();
    QString actionDisplayName(const QString& actionKey) const;

    bool m_loading{ false };
    bool m_applyingShortcut{ false };
};
