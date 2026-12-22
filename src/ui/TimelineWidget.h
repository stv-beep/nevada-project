#pragma once
#include "core/Document.h"
#include <QWidget>
#include <functional>
#include "Waveforms.h"
#include "Thumbnails.h"
#include <optional>
#include <QTimer>

class TimelineWidget : public QWidget {
    Document& d;
    Waveforms waves{this};
    Thumbnails thumbs{this};
    int fromTrack=0, toTrack=0;
    int headerId=0, dropIndex=-1, dragY=0;
    QTimer trackScroll;
    void positionTrack(int y);
    void editTrackVolume(int id);
    int volumeTrackId = 0;
    int volumeGrabOffset = 0;
    std::optional<double> draggedVolumeDb;
    void dragTrackVolume(int x);
    void contextMenuEvent(QContextMenuEvent*) override;
    bool panning=false;
    int initialScroll=0;
    int wheelRemainder=0;
    using Edge=Document::Edge;
    struct Handle { int id; Edge edge; Time at; };
    std::optional<Handle> handleAt(QPoint point);
    std::optional<Handle> drag;
    Event* eventAt(QPoint point);
    QRect panCropButton(const Track& track, const Event& event, int trackY) const;
    int panCropHit(QPoint point);
    void openPanCrop(int id);
    int panCropPressed = 0;
    Event* gainAt(QPoint point);
    int gainDrag=0;
    double initialGain=1;
    Time target=0;
    std::vector<Event> edits;
    static constexpr int head=180, ruler=40, row=78;
    double scale=75, zoomTarget=75;
    int zoomAnchor=180;
    QTimer zoomTimer;
    QTimer scrubScroll;
    bool scrubbing=false;
    int scrubPointer=0;
    double scrubGrabOffset=0;
    bool playheadHit(QPoint point) const;
    void startScrub(int px, bool grab);
    void scrubTo(int px);
    int scroll=0, top=0;
    std::optional<Time> renderPosition;
    int scrollBeforeRender=0;
    QPoint origin;
    Time anchor=0, delta=0;
    bool moving=false, selecting=false;
    int x(Time t) const { return head + int(toSeconds(t)*scale) - scroll; }
    Time timeAt(int px) const;
    Track* trackAt(int y);
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;
    bool dropOnNewTrack(const QDropEvent& event);
    std::optional<QPoint> newTrackDrop;
public:
    explicit TimelineWidget(Document&);
    std::function<void(QStringList,Time,int,bool)> importFiles;
    std::function<void()> pause;
    void zoom(double factor, int at=-1);
    void follow();
    void resetView();
    void setRenderPosition(std::optional<Time> position);
    void addTitle(Time at,int track);
    void showTrack(int id);
    std::function<QString(const QString&)> proxyPath;
};
