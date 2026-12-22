#pragma once
#include "core/Project.h"
#include <QListWidget>
#include <QFutureWatcher>

// "Project Media" window: lists imported media, drag items to the timeline.
class MediaPoolWidget : public QListWidget {
    Q_OBJECT
public:
    explicit MediaPoolWidget(QWidget* parent = nullptr);
    void addMedia(const MediaInfo& m, const QImage& thumb);
    void removeMedia(int id);
    void clearMedia() { clear(); }
    QList<int> selectedMediaIds() const;
    static const char* mimeType() { return "application/x-nevada-media"; }

signals:
    void filesDropped(const QStringList& files);
    void mediaActivated(int mediaId, bool newTracks);

protected:
    void paintEvent(QPaintEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    QMimeData* mimeData(const QList<QListWidgetItem*> items) const override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    QFutureWatcher<QImage> stillThumbnail;
    QPersistentModelIndex pendingStill;
    QList<QPersistentModelIndex> cachedStills;
    bool thumbnailBusy = false;
    QIcon stillPlaceholder;
};
