// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

class QPushButton;

class DelayCountdownWidget : public QWidget
{
    Q_OBJECT
public:
    explicit DelayCountdownWidget(int seconds, QWidget* parent = nullptr);

    void cancel();

signals:
    void countdownFinished();
    void cancelled();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onTick();

private:
    void positionBottomRight();

    int m_totalMs{ 3000 };
    QElapsedTimer m_elapsed;
    QTimer m_tickTimer;
    QPushButton* m_cancelBtn{ nullptr };
    bool m_done{ false };
};
