// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "screenrecorder.h"

#include <QElapsedTimer>
#include <QRect>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QToolButton;

namespace RecordingInternal {
class RecordingFrameOverlay;
} // namespace RecordingInternal

class RecordingHudWidget : public QWidget
{
    Q_OBJECT
public:
    RecordingHudWidget(const QRect& logicalRect,
                       const QRect& physicalRect,
                       QWidget* parent = nullptr);
    ~RecordingHudWidget() override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private slots:
    void onFormatChanged(RecordingFormat fmt);
    void onFpsChanged(int index);
    void onStartClicked();
    void onStopClicked();
    void onCancelClicked();
    void onRecorderStateChanged(ScreenRecorder::State state);
    void onRecorderFinished(const QString& outputPath);
    void onRecorderFailed(const QString& errorMessage);
    void onOpenFolderClicked();
    void onCopyPathClicked();
    void updateElapsedTimer();

private:
    enum class UiPhase
    {
        Ready,
        Recording,
        ConvertingGif,
        Completed,
        Error
    };

    void setupUi();
    void positionWindows();
    void loadPreferences();
    void savePreferences();
    void rebuildFpsOptions(int preferredFps);
    void setUiPhase(UiPhase phase, const QString& detailText = QString());

    QRect m_logicalRect;
    QRect m_physicalRect;
    ScreenRecorder* m_recorder{ nullptr };
    RecordingInternal::RecordingFrameOverlay* m_frameOverlay{ nullptr };

    UiPhase m_phase{ UiPhase::Ready };
    RecordingFormat m_format{ RecordingFormat::Mp4 };
    int m_fps{ 30 };
    bool m_drawMouse{ true };
    QString m_ffmpegPath;
    QString m_lastSavedPath;

    QTimer m_elapsedUiTimer;
    QElapsedTimer m_recordStopwatch;
    QTimer m_autoCloseTimer;

    QLabel* m_statusDot{ nullptr };
    QLabel* m_statusLabel{ nullptr };
    QLabel* m_sizeLabel{ nullptr };

    QPushButton* m_mp4Btn{ nullptr };
    QPushButton* m_gifBtn{ nullptr };
    QComboBox* m_fpsCombo{ nullptr };
    QPushButton* m_cursorBtn{ nullptr };
    QPushButton* m_startBtn{ nullptr };
    QPushButton* m_stopBtn{ nullptr };
    QPushButton* m_openDirBtn{ nullptr };
    QPushButton* m_copyPathBtn{ nullptr };
    QPushButton* m_cancelBtn{ nullptr };

    bool m_dragging{ false };
    QPoint m_dragOffset;
    bool m_userPositioned{ false };
    bool m_loadingPrefs{ false };
};
