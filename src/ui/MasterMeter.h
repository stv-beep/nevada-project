#pragma once
#include "engine/StereoPeak.h"
#include <QWidget>
#include <array>

class QPushButton;

class MasterMeter : public QWidget {
public:
    explicit MasterMeter(QWidget* parent=nullptr);
    void showPeak(StereoPeak peak);
    void stop(StereoPeak lastPeak);
    void reset();

private:
    void paintEvent(QPaintEvent*) override;
    void markClip(StereoPeak peak);
    QPushButton* m_clip;
    std::array<float, 2> m_db{-60.0f, -60.0f};
};
