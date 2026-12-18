#include "ui/PreviewWidget.h"
#include <QPainter>

static const int kInfoH = 34;

PreviewWidget::PreviewWidget(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(200, 140);
}

void PreviewWidget::setFrame(const QImage& img) {
    m_frame = img;
    fresh=true;
    update(videoRect());
}

void PreviewWidget::setInfo(const QString& project, const QString& preview) {
    m_projInfo = project;
    m_prevInfo = preview;
    update();
}

QRect PreviewWidget::videoRect() const {
    QRect area(4, 4, width() - 8, height() - kInfoH - 8);
    int w = area.width(), h = int(w / m_aspect);
    if (h > area.height()) { h = area.height(); w = int(h * m_aspect); }
    return QRect(area.x() + (area.width() - w) / 2, area.y() + (area.height() - h) / 2, w, h);
}

void PreviewWidget::resizeEvent(QResizeEvent*) { emit resized(); }

void PreviewWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0x1a, 0x1a, 0x1a));
    QRect vr = videoRect();
    if (m_frame.isNull()) {
        p.fillRect(vr, Qt::black);
    } else {
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(vr, m_frame);
        if(fresh){++painted;fresh=false;}
    }
    // info area like VEGAS: Project / Preview lines
    QRect info(0, height() - kInfoH, width(), kInfoH);
    p.fillRect(info, QColor(0x2a, 0x2a, 0x2a));
    p.setPen(QColor(0xbb, 0xbb, 0xbb));
    QFont f = font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    p.drawText(info.adjusted(8, 2, -8, -kInfoH / 2), Qt::AlignLeft | Qt::AlignVCenter, m_projInfo);
    p.drawText(info.adjusted(8, kInfoH / 2, -8, -2), Qt::AlignLeft | Qt::AlignVCenter, m_prevInfo);
}
