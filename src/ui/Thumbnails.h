#pragma once
#include "core/Project.h"
#include "media/VideoDecoder.h"
#include <QWidget>
#include <QTimer>
#include <QThreadPool>
#include <map>
#include <set>

class Thumbnails : public QObject {
    using Key=std::pair<QString,Time>;
    struct Sample { QImage image; quint64 used; };
    struct Request { Key key; QString path; bool still, hardware; int distance; };
    QWidget* view;
    std::map<Key,Sample> cache;
    quint64 stamp=0;
    std::set<Key> requested;
    std::vector<Request> visible, nearby;
    bool busy=false;
    QThreadPool pool;
    VideoDecoder decoder;
    QString currentPath;
    QTimer release, repaint;
    void dispatch();
    const QImage* approximate(const Key& key,Time radius);
public:
    explicit Thumbnails(QWidget* parent);
    ~Thumbnails() override {pool.clear();pool.waitForDone();}
    void beginFrame();
    void draw(QPainter& painter,const MediaInfo& media,const Event& event,QRect box,double scale,QRect viewport);
    void endFrame();
};
