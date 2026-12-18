// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ocrtypes.h"

#include <QImage>
#include <QPixmap>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSplitter;
class RapidOcrEngine;

namespace OcrInternal {
class OcrImageCanvas;
}

class OcrResultDialog : public QWidget
{
    Q_OBJECT
public:
    explicit OcrResultDialog(RapidOcrEngine* engine,
                             const QPixmap& sourcePixmap,
                             const QString& initialProfile,
                             OcrLayoutMode initialLayout,
                             bool initialDirectCopy,
                             bool autoStart = true,
                             QWidget* parent = nullptr);

    void setInitialResult(const OcrResult& result);

signals:
    void layoutModeChanged(OcrLayoutMode mode);
    void directCopyChanged(bool enabled);
    void languageChanged(const QString& profileName);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onRecognitionFinished(quint64 requestId, const OcrResult& result);
    void onCopyTextClicked();
    void onCopyImageClicked();
    void onTogglePinClicked(bool checked);
    void onLanguageChanged(int index);
    void onSettingsClicked();

private:
    void setupUi();
    void startRecognition();
    void applyFormattedResult();
    void setStatus(const QString& text, const QColor& accentColor, bool busy);
    void highlightLineInEditor(int lineIndex);

    QPointer<RapidOcrEngine> m_engine;
    QPixmap m_sourcePixmap;
    QImage m_sourceImage;
    QString m_currentProfile;
    OcrLayoutMode m_layoutMode{ OcrLayoutMode::PreserveLines };
    bool m_directCopy{ false };

    quint64 m_activeReqId{ 0 };
    OcrResult m_lastResult;
    bool m_copyResetScheduled{ false };

    // Top bar
    QWidget* m_headerBar{ nullptr };
    QPushButton* m_layoutBtn{ nullptr };
    QPushButton* m_settingsBtn{ nullptr };
    QPushButton* m_pinBtn{ nullptr };
    QPushButton* m_minBtn{ nullptr };
    QPushButton* m_maxBtn{ nullptr };
    QPushButton* m_closeBtn{ nullptr };
    bool m_draggingWindow{ false };
    QPoint m_dragOffset;

    // Split panes
    QSplitter* m_splitter{ nullptr };
    OcrInternal::OcrImageCanvas* m_canvas{ nullptr };
    QLabel* m_resolutionLabel{ nullptr };
    QPushButton* m_zoomOutBtn{ nullptr };
    QLabel* m_zoomPctLabel{ nullptr };
    QPushButton* m_zoomInBtn{ nullptr };
    QPushButton* m_zoomOneToOneBtn{ nullptr };
    QPushButton* m_copyImageBtn{ nullptr };

    QPushButton* m_copyTextBtn{ nullptr };
    QProgressBar* m_progressBar{ nullptr };
    QPlainTextEdit* m_textEdit{ nullptr };

    // Bottom bar
    QLabel* m_statusIconLabel{ nullptr };
    QLabel* m_statusTextLabel{ nullptr };
    QCheckBox* m_directCopyCheck{ nullptr };
    QComboBox* m_languageCombo{ nullptr };
};
