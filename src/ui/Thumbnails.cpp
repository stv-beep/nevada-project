#include "Thumbnails.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QPainter>
#include <QImageReader>

Thumbnails::Thumbnails(QWidget* parent):view(parent){
    pool.setMaxThreadCount(1);
    release.setSingleShot(true);
    repaint.setSingleShot(true);
    connect(&repaint,&QTimer::timeout,view,[this]{view->update();});
    connect(&release,&QTimer::timeout,this,[this]{
        QtConcurrent::run(&pool,[this]{decoder.close();currentPath.clear();});
    });
}

void Thumbnails::beginFrame(){
    requested.clear();
    visible.clear();
    nearby.clear();
}

const QImage* Thumbnails::approximate(const Key& key,Time radius){
    auto after=cache.lower_bound(key);
    const QImage* result=nullptr;
    auto check=[&](auto it){
        if(it==cache.end() || it->first.first!=key.first || it->second.image.isNull()) return;
        Time distance=std::abs(it->first.second-key.second);
        if(distance<=radius){radius=distance;result=&it->second.image;}
    };
    check(after);
    if(after!=cache.begin()) check(std::prev(after));
    return result;
}

void Thumbnails::draw(QPainter& painter,const MediaInfo& m,const Event& ev,QRect box,double scale,QRect viewport){
    // Align tiles to the event, so panning never changes the sample times.
    constexpr int stride=78;
    int margin=std::max(3*stride,viewport.width()/2);
    QRect range=box.intersected(viewport.adjusted(-margin,0,margin,0));
    if(range.isEmpty()) return;
    int first=box.left()+(range.left()-box.left())/stride*stride;
    Time interval=fromSeconds(stride/scale);
    Time quantum=std::clamp<Time>(interval/6,1,100000);
    for(int x=first;x<=range.right();x+=stride){
        bool onScreen=x+stride>viewport.left() && x<=viewport.right();
        Time t=m.isImage?0:ev.offset+fromSeconds((x-box.left())/scale);
        t=std::max(ev.offset,t/quantum*quantum);
        Key key{m.path,m.isImage?0:t};
        const QImage* image=nullptr;
        auto found=cache.find(key);
        if(found!=cache.end()){
            found->second.used=++stamp;
            image=&found->second.image;
        }else{
            if(requested.insert(key).second){
                int distance=std::max(viewport.left()-x-stride,x-viewport.right());
                bool hardware=m.proxyPath.isEmpty() && std::max(m.width,m.height)>=3840;
                (onScreen?visible:nearby).push_back({key,m.videoPath(),m.isImage,hardware,distance});
            }
            if(onScreen) image=approximate(key,2*interval);
        }
        if(!onScreen || !image || image->isNull()) continue;
        QRect tile(x,box.top(),stride-1,box.height());
        auto size=image->size().scaled(tile.size(),Qt::KeepAspectRatioByExpanding);
        QRect target(QPoint(),size);
        target.moveCenter(tile.center());
        painter.save();
        painter.setClipRect(tile,Qt::IntersectClip);
        painter.drawImage(target,*image);
        painter.restore();
    }
}

void Thumbnails::endFrame(){
    // Pop the leftmost visible request first, then preload both sides.
    std::reverse(visible.begin(),visible.end());
    std::stable_sort(nearby.begin(),nearby.end(),[](auto& a,auto& b){return a.distance>b.distance;});
    dispatch();
}

void Thumbnails::dispatch(){
    if(busy) return;
    auto& queue=visible.empty()?nearby:visible;
    while(!queue.empty() && cache.count(queue.back().key)) queue.pop_back();
    if(queue.empty()){
        if(!nearby.empty()) dispatch();
        return;
    }
    Request job=queue.back();
    queue.pop_back();
    busy=true;
    release.stop();
    QtConcurrent::run(&pool,[this,job]{
        QImage image;
        if(job.still){
            QImageReader reader(job.path);
            reader.setScaledSize(reader.size().scaled(100,100,Qt::KeepAspectRatio));
            image=reader.read();
        }else{
            if(job.path!=currentPath) currentPath=decoder.open(job.path,job.hardware,2)?job.path:QString();
            if(currentPath==job.path){
                // Proxies have a keyframe every 30 frames. Seek over longer gaps.
                decoder.setSeekThreshold(job.path==job.key.first ? 3*kSecond : kSecond/2);
                auto size=QSize(decoder.width(),decoder.height()).scaled(82,82,Qt::KeepAspectRatio);
                image=decoder.frameAt(job.key.second,std::max(2,size.width()&~1),std::max(2,size.height()&~1));
            }
        }
        QMetaObject::invokeMethod(this,[this,image,job]{
            busy=false;
            if(cache.size()>=768){
                auto oldest=std::min_element(cache.begin(),cache.end(),[](auto& a,auto& b){
                    return a.second.used<b.second.used;
                });
                cache.erase(oldest);
            }
            cache[job.key]={image,++stamp};
            if(!repaint.isActive()) repaint.start(24);
            release.start(5000);
            dispatch();
        },Qt::QueuedConnection);
    });
}
