#include "ui/MediaPoolWidget.h"
#include <QDragEnterEvent>
#include <QMimeData>
#include <QPainter>
#include <QUrl>

MediaPoolWidget::MediaPoolWidget(QWidget* parent) : QListWidget(parent) {
    setViewMode(QListView::IconMode);
    setIconSize(QSize(128, 72));
    setGridSize(QSize(150, 110));
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(false);
    setWordWrap(true);
    connect(this, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem* it) { emit mediaActivated(it->data(Qt::UserRole).toInt()); });
}

void MediaPoolWidget::addMedia(const MediaInfo& m, const QImage& thumb) {
    QPixmap pm(128, 72);
    pm.fill(QColor(0x18, 0x18, 0x18));
    QPainter p(&pm);
    if (!thumb.isNull()) {
        QImage t = thumb.scaled(128, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        p.drawImage((128 - t.width()) / 2, (72 - t.height()) / 2, t);
    } else {
        p.setPen(QColor(0x7f, 0xbf, 0x9f));
        p.drawText(pm.rect(), Qt::AlignCenter, m.hasAudio ? QString::fromUtf8("\xE2\x99\xAA Audio") : "?");
    }
    p.end();
    auto* it = new QListWidgetItem(QIcon(pm), m.fileName());
    it->setData(Qt::UserRole, m.id);
    QString tip = m.path;
    if (m.hasVideo) tip += QString("\nVideo: %1x%2 %3 fps %4").arg(m.width).arg(m.height)
                               .arg(m.fps.value(), 0, 'f', 3).arg(m.videoCodec);
    if (m.hasAudio) tip += QString("\nAudio: %1 Hz, %2 ch %3").arg(m.sampleRate).arg(m.channels).arg(m.audioCodec);
    if (!m.isImage) tip += QString("\nLength: %1 s").arg(toSeconds(m.duration), 0, 'f', 2);
    it->setToolTip(tip);
    addItem(it);
}

void MediaPoolWidget::removeMedia(int id) {
    for (int i = count() - 1; i >= 0; --i)
        if (item(i)->data(Qt::UserRole).toInt() == id) delete takeItem(i);
}

QList<int> MediaPoolWidget::selectedMediaIds() const {
    QList<int> ids;
    for (auto* it : selectedItems()) ids << it->data(Qt::UserRole).toInt();
    return ids;
}

QMimeData* MediaPoolWidget::mimeData(const QList<QListWidgetItem*> items) const {
    auto* md = new QMimeData;
    QByteArray data;
    for (auto* it : items) data += QByteArray::number(it->data(Qt::UserRole).toInt()) + ",";
    md->setData(mimeType(), data);
    return md;
}

void MediaPoolWidget::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    else QListWidget::dragEnterEvent(e);
}

void MediaPoolWidget::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    else QListWidget::dragMoveEvent(e);
}

void MediaPoolWidget::dropEvent(QDropEvent* e) {
    if (e->mimeData()->hasUrls()) {
        QStringList files;
        for (const QUrl& u : e->mimeData()->urls())
            if (u.isLocalFile()) files << u.toLocalFile();
        emit filesDropped(files);
        e->acceptProposedAction();
        return;
    }
    e->ignore();
}
