// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "utils/liquidglasstheme.h"

#include <QDialog>
#include <QPoint>
#include <QVector>

class QCheckBox;
class QFrame;
class QLabel;
class QPushButton;
class QStackedWidget;

/**
 * @brief 首次安装 / 首次启动或托盘重开的 4 步液态玻璃前端引导窗口
 */
class WelcomeGuideDialog : public QDialog
{
    Q_OBJECT
public:
    explicit WelcomeGuideDialog(QWidget* parent = nullptr);

    static bool isCompleted();
    static void setCompleted(bool done);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void setupUi();
    void applyTheme();
    void goToStep(int stepIndex);
    void finishGuide(bool showToastNotice);
    void triggerTrialCapture();
    void refreshDynamicLabels();
    void syncAutostartChecks(bool checked);

    QWidget* buildStep1CapturePage();
    QWidget* buildStep2ToolboxPage();
    QWidget* buildStep3CustomizePage();
    QWidget* buildStep4TrayReadyPage();

    QFrame* m_shell{ nullptr };
    QWidget* m_headerBar{ nullptr };
    QStackedWidget* m_stack{ nullptr };
    QVector<QPushButton*> m_stepDots;
    QVector<QFrame*> m_cards;
    QVector<QWidget*> m_illustrations;

    QLabel* m_titleLabel{ nullptr };
    QLabel* m_badgeLabel{ nullptr };
    QLabel* m_stepIndicatorLabel{ nullptr };
    QLabel* m_captureHotkeyPill{ nullptr };
    QLabel* m_pinHotkeyPill{ nullptr };
    QLabel* m_readySummaryLabel{ nullptr };

    QPushButton* m_skipBtn{ nullptr };
    QPushButton* m_closeBtn{ nullptr };
    QPushButton* m_prevBtn{ nullptr };
    QPushButton* m_nextBtn{ nullptr };
    QPushButton* m_trialCaptureBtn{ nullptr };
    QPushButton* m_openSettingsBtn{ nullptr };

    // 主题预览卡片（Step 3）
    QPushButton* m_themeLiquidDarkBtn{ nullptr };
    QPushButton* m_themeLiquidLightBtn{ nullptr };
    QPushButton* m_themeCyberBtn{ nullptr };
    QPushButton* m_themeQuantumBtn{ nullptr };

    // 快捷设置开关
    QCheckBox* m_footerAutostartCheck{ nullptr };
    QCheckBox* m_pageAutostartCheck{ nullptr };
    QCheckBox* m_prtscEnableCheck{ nullptr };
    QCheckBox* m_disableWinSnipCheck{ nullptr };

    int m_currentStep{ 0 };
    int m_appliedThemeId{ -1 };
    bool m_loading{ false };
    bool m_suppressFinishToast{ false };
    bool m_dragging{ false };
    QPoint m_dragOffset;
};
