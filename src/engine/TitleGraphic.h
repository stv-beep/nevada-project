#pragma once

#include "core/Project.h"
#include <QImage>
#include <QPoint>

struct TitleGraphic {
    QImage image;
    QPoint origin;
};

TitleGraphic makeTitleGraphic(const TitleStyle& style, QSize canvas);
