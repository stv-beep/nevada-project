#include "Waveforms.h"
#include "ui/Language.h"
#include "media/AudioDecoder.h"
#include "engine/Compositor.h"
#include <QPainter>
#include <QSet>
#include <QtConcurrent/QtConcurrentRun>

Waveforms::Waveforms(QWidget* widget):view(widget) {
    pool.setMaxThreadCount(1);
}

Waveforms::~Waveforms() {
    for(auto& entry:cache) entry->cancelled=true;
    pool.clear();
    pool.waitForDone();
}

void Waveforms::sync(const ProjectData& project) {
    QSet<QString> active;
    for(const auto& track:project.tracks) {
        if(track.type!=TrackType::Audio) continue;
        for(const auto& event:track.events) {
            auto media=project.findMedia(event.mediaId);
            if(!media || !media->hasAudio) continue;
            const QString path=media->path;
            active.insert(path);
            if(cache.contains(path)) continue;
            auto entry=std::make_shared<Entry>();
            cache.insert(path,entry);
            const auto duration=media->duration;
            QtConcurrent::run(&pool,[this,path,entry,duration]{
                if(entry->cancelled) return;
                AudioDecoder decoder;
                constexpr int rate=24000, samples=rate/100;
                const int64_t count=decoder.open(path,rate)?(duration+9999)/10000:0;
                float buffer[samples*2*20];
                QByteArray peaks;
                for(int64_t i=0;i<count && !entry->cancelled;i+=20){
                    int n=int(std::min<int64_t>(20,count-i));
                    decoder.read(i*samples,n*samples,buffer);
                    for(int j=0;j<n;++j){
                        float peak=0;
                        for(int k=j*samples*2;k<(j+1)*samples*2;++k)
                            peak=std::max(peak,std::abs(buffer[k]));
                        peaks.append(char(std::lround(255*std::min(1.f,peak))));
                    }
                    if(i && peaks.size()<1000 && i+n<count) continue;
                    QMetaObject::invokeMethod(this,[this,entry,peaks]{
                        if(entry->cancelled) return;
                        entry->peaks.append(peaks);
                        view->update();
                    },Qt::QueuedConnection);
                    peaks.clear();
                }
                QMetaObject::invokeMethod(this,[this,entry]{
                    entry->finished=true;
                    view->update();
                },Qt::QueuedConnection);
            });
        }
    }
    for(auto it=cache.begin();it!=cache.end();){
        if(active.contains(it.key())) {++it;continue;}
        it.value()->cancelled=true;
        it=cache.erase(it);
    }
}

void Waveforms::paint(QPainter& painter,const QString& path,const Event& event,
                      QRect box,double pixelsPerSecond,const QColor& color){
    auto entry=cache.value(path);
    if(!entry) return;
    const auto& data=entry->peaks;
    painter.setPen(color);
    if(data.isEmpty()){
        painter.drawText(box.adjusted(6,0,-4,0),Qt::AlignVCenter,
                         entry->finished?Ui::text("Audio no disponible"):Ui::text("Calculando onda…"));
        return;
    }
    const int mid=box.center().y();
    const auto visible=box.intersected(painter.clipBoundingRect().toRect());
    for(int px=visible.left();px<=visible.right();++px){
        double seconds=(px-box.left())/pixelsPerSecond;
        int a=int((toSeconds(event.offset)+seconds)*100);
        if(a>=data.size()) break;
        int b=std::min(data.size(),std::max(a+1,int((toSeconds(event.offset)+seconds+1/pixelsPerSecond)*100)));
        int peak=0;
        for(int i=a;i<b;++i) peak=std::max(peak,int(uchar(data[i])));
        double gain=event.gain*eventFade(event,event.start+fromSeconds(seconds));
        int h=int((box.height()/2-2)*std::sqrt(std::clamp(gain*peak/255.,0.,1.)));
        painter.drawLine(px,mid-h,px,mid+h);
    }
}
