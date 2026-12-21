#include "ui/MasterMeter.h"
#include "ui/Language.h"
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>

MasterMeter::MasterMeter(QWidget* parent) : QWidget(parent) {
    setFixedWidth(96);
    setMinimumHeight(126);
    setAccessibleName(Ui::text("Medidor maestro estéreo"));
    setToolTip(Ui::text("Picos de la mezcla estéreo en dBFS durante la reproducción."));
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 0, 8, 5);
    layout->addStretch();
    m_clip = new QPushButton("CLIP");
    m_clip->setObjectName("masterClip");
    m_clip->setAccessibleName(Ui::text("Restablecer aviso de saturación"));
    m_clip->setToolTip(Ui::text("La mezcla ha superado 0 dBFS. Haz clic para restablecer el aviso."));
    m_clip->setStyleSheet("QPushButton { padding:2px; color:white; background:#a63836; }"
                          "QPushButton:disabled { color:#999; background:#303030; }");
    m_clip->setEnabled(false);
    layout->addWidget(m_clip);
    connect(m_clip, &QPushButton::clicked, this, [this] { m_clip->setEnabled(false); });
}

void MasterMeter::markClip(StereoPeak peak) {
    if (peak.clipped()) m_clip->setEnabled(true);
}

void MasterMeter::showPeak(StereoPeak peak) {
    markClip(peak);
    auto falloff = [](float previous, float current) {
        const float db = 20.0f * std::log10(std::clamp(current, 0.001f, 1.0f));
        return std::max(db, previous - 1.5f);
    };
    const std::array<float, 2> levels{falloff(m_db[0], peak.left), falloff(m_db[1], peak.right)};
    if (levels == m_db) return;
    m_db = levels;
    update();
}

void MasterMeter::stop(StereoPeak lastPeak) {
    markClip(lastPeak);
    m_db = {-60.0f, -60.0f};
    update();
}

void MasterMeter::reset() {
    stop({});
    m_clip->setEnabled(false);
}

void MasterMeter::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    painter.setPen(palette().windowText().color());
    painter.drawText(QRect(0, 1, width(), 23), Qt::AlignCenter, Ui::text("Maestro"));

    constexpr int top = 31;
    const int bottom = m_clip->geometry().top() - 23;
    if (bottom <= top) return;
    const auto row = [bottom](float db) { return top + qRound((bottom - top) * (-db / 60.0f)); };
    const int ticks[] = {0, -6, -12, -24, -48, -60};
    auto font = painter.font();
    font.setPixelSize(10);
    painter.setFont(font);
    for (int tick : ticks) {
        const int y = row(float(tick));
        painter.setPen(palette().mid().color());
        painter.drawLine(41, y, 46, y);
        painter.setPen(palette().windowText().color());
        if (tick != -6 || y - top >= painter.fontMetrics().height())
            painter.drawText(QRect(51, y - 6, 43, 12), Qt::AlignVCenter, QString::number(tick));
    }

    const QString channels[] = {Ui::text("I"), Ui::text("D")};
    for (int i = 0; i < int(m_db.size()); ++i) {
        const int x = 10 + i * 17;
        const int peak = row(m_db[i]);
        const int warning = row(-12);
        painter.fillRect(x, top, 12, bottom - top, palette().base());
        painter.fillRect(x, std::max(peak, warning), 12, bottom - std::max(peak, warning), QColor("#4eb58b"));
        if (peak < warning) painter.fillRect(x, peak, 12, warning - peak, QColor("#e6b753"));
        painter.setPen(palette().windowText().color());
        painter.drawText(QRect(x, bottom + 2, 12, 16), Qt::AlignCenter, channels[i]);
    }
}
