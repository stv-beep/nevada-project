#include "ui/MediaPoolWidget.h"
#include "ui/Language.h"
#include "media/MediaProbe.h"
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QUrl>
#include <QtConcurrentRun>

namespace {
constexpr int thumbnailPathRole = Qt::UserRole + 1;
constexpr int thumbnailReadyRole = Qt::UserRole + 2;
}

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
    setLayoutMode(QListView::Batched);
    {
        QPixmap tile(128, 72);
        tile.fill(QColor("#181818"));
        QPainter painter(&tile);
        painter.setPen(QColor("#a8a8a8"));
        painter.drawText(tile.rect(), Qt::AlignCenter, "…");
        painter.end();
        stillPlaceholder = QIcon(tile);
    }
    connect(&stillThumbnail, &QFutureWatcher<QImage>::finished, this, [this] {
        thumbnailBusy = false;
        if (pendingStill.isValid()) {
            auto* entry = itemFromIndex(pendingStill);
            const auto image = stillThumbnail.result();
            if (!image.isNull()) {
                entry->setIcon(QIcon(QPixmap::fromImage(image)));
                cachedStills.append(pendingStill);
                if (cachedStills.size() > 256) {
                    if (auto* oldest = itemFromIndex(cachedStills.takeFirst())) {
                        oldest->setIcon(stillPlaceholder);
                        oldest->setData(thumbnailReadyRole, false);
                    }
                }
            }
            entry->setData(thumbnailReadyRole, true);
        }
        pendingStill = QPersistentModelIndex();
        viewport()->update();
    });
    connect(this, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem* it) { emit mediaActivated(it->data(Qt::UserRole).toInt(), false); });
}

void MediaPoolWidget::paintEvent(QPaintEvent* e) {
    QListWidget::paintEvent(e);
    if (thumbnailBusy) return;
    for (int i = 0; i < count(); ++i) {
        const auto* entry = item(i);
        const auto path = entry->data(thumbnailPathRole).toString();
        if (path.isEmpty() || entry->data(thumbnailReadyRole).toBool() ||
            !viewport()->rect().intersects(visualItemRect(entry))) continue;
        pendingStill = indexFromItem(entry);
        thumbnailBusy = true;
        stillThumbnail.setFuture(QtConcurrent::run([path] {
            MediaInfo image;
            image.path = path;
            image.isImage = true;
            return MediaProbe::thumbnail(image, 128, 72);
        }));
        break;
    }
}

void MediaPoolWidget::contextMenuEvent(QContextMenuEvent* e) {
    const auto* item = itemAt(e->pos());
    if (!item) return;
    const int id = item->data(Qt::UserRole).toInt();
    QMenu menu(this);
    auto* insert = menu.addAction(Ui::text("Insertar en el cursor"));
    auto* fresh = menu.addAction(Ui::text("Insertar en pista nueva"));
    auto* choice = menu.exec(e->globalPos());
    if (choice == insert || choice == fresh) emit mediaActivated(id, choice == fresh);
}

void MediaPoolWidget::addMedia(const MediaInfo& m, const QImage& thumb) {
    QIcon icon = stillPlaceholder;
    if (!m.isImage || !thumb.isNull()) {
        QPixmap tile(128, 72);
        tile.fill(QColor("#181818"));
        QPainter painter(&tile);
        if (!thumb.isNull()) {
            const auto size = thumb.size().scaled(128, 72, Qt::KeepAspectRatio);
            QRect target(QPoint(), size);
            target.moveCenter(tile.rect().center());
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(target, thumb);
        } else {
            painter.setPen(QColor("#7fbf9f"));
            painter.drawText(tile.rect(), Qt::AlignCenter, m.hasAudio ? QString("♪ Audio") : QString("?"));
        }
        painter.end();
        icon = QIcon(tile);
    }
    auto* it = new QListWidgetItem(icon, m.fileName());
    it->setData(Qt::UserRole, m.id);
    if (m.isImage && thumb.isNull()) it->setData(thumbnailPathRole, m.path);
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
