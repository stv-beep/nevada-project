#include "TitleGraphic.h"
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

TitleGraphic makeTitleGraphic(const TitleStyle& style, QSize canvas) {
    if(canvas.isEmpty() || style.text.trimmed().isEmpty()) return {};

    // Lay out at a fixed reference size so the anchor and text proportions
    // match in small previews and high-resolution exports.
    constexpr int fontPixels=1000;
    QFont font(style.family);
    font.setPixelSize(fontPixels);
    font.setBold(style.bold);
    font.setItalic(style.italic);
    QFontMetricsF metrics(font);
    QPainterPath text;
    const auto lines=style.text.split('\n');
    qreal baseline=0;
    for(const auto& line:lines){
        text.addText(-metrics.horizontalAdvance(line)/2,baseline,font,line);
        baseline+=metrics.lineSpacing();
    }
    if(text.isEmpty()) return {};
    const auto center=text.boundingRect().center();
    const auto fontSize=std::min(canvas.width(),canvas.height())*style.size/100.;
    const QPointF anchor(canvas.width()*style.x/100.,canvas.height()*style.y/100.);
    QTransform placement;
    placement.translate(anchor.x(),anchor.y());
    placement.scale(fontSize/fontPixels,fontSize/fontPixels);
    placement.translate(-center.x(),-center.y());
    text=placement.map(text);

    const qreal outline=fontSize*style.outline/100.;
    const QPointF shadowOffset(fontSize*.075,fontSize*.09);
    QRectF bounds=text.boundingRect();
    if(style.shadow) bounds=bounds.united(bounds.translated(shadowOffset));
    const qreal pad=outline/2+2;
    const auto pixels=bounds.adjusted(-pad,-pad,pad,pad).toAlignedRect()
        .intersected(QRect(QPoint(),canvas));
    if(pixels.isEmpty()) return {};

    QImage image(pixels.size(),QImage::Format_ARGB32_Premultiplied);
    if(image.isNull()) return {};
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(-pixels.topLeft());
    if(style.shadow) painter.fillPath(text.translated(shadowOffset),QColor(0,0,0,190));
    if(outline>0) painter.strokePath(text,QPen(style.outlineColor,outline,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter.fillPath(text,style.color);
    painter.end();
    return {image,pixels.topLeft()};
}
