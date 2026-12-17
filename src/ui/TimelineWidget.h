#pragma once
#include "core/Document.h"
#include <QWidget>
#include <functional>
#include "Waveforms.h"
#include <optional>

class TimelineWidget : public QWidget {
    Document& d;
    Waveforms waves{this};
    using Edge=Document::Edge;
    struct Handle { int id; Edge edge; Time at; };
    std::optional<Handle> handleAt(QPoint point);
    std::optional<Handle> drag;
    Time target=0;
    std::vector<Event> edits;
    static constexpr int head=180, ruler=40, row=78;
    double scale=75;
    int scroll=0, top=0;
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
    void dropEvent(QDropEvent*) override;
public:
    explicit TimelineWidget(Document&);
    std::function<void(QStringList,Time,int)> importFiles;
    std::function<void()> pause;
    void zoom(double factor, int at=-1);
    void follow();
};
