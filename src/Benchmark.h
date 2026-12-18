#pragma once
#include "engine/Compositor.h"
#include "engine/Renderer.h"
#include "media/MediaProbe.h"
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include "engine/Playback.h"
#include "ui/RenderUsage.h"
#include <QFileInfo>
#include <QJsonDocument>

// Measure sustained throughput separately from initial seeking. Never overwrite an export.
inline int benchmark(const QStringList& args) {
    const bool renderOnly=args.value(1)=="--benchmark-render";
    if(renderOnly ? args.size()!=7 : (args.size()!=5 && args.size()!=6)) return 2;
    if(QFileInfo::exists(args[4]) || !args[4].endsWith(".mp4")) return 2;
    QFile file(args[2]);
    if(!file.open(QIODevice::ReadOnly)) return 3;
    auto obj=QJsonDocument::fromJson(file.readAll()).object();
    if(obj["format"]!="nevada-project") return 4;
    auto p=ProjectData::fromJson(obj);
    if(!(p.fps==Rational{60,1})) return 5;
    for(auto& m:p.media)
        if(!QFileInfo(m.path).isFile() || !MediaProbe::probe(m.path,m)) return 6;
    RenderSettings settings;
    settings.start=fromSeconds(args[3].toDouble());
    const int seconds=args.size()>=6?args[5].toInt():3;
    if(seconds<1 || seconds>120) return 7;
    const int frames=seconds*60;
    settings.end=settings.start+seconds*kSecond;
    if(settings.start<0 || settings.end>p.duration()) return 7;
    settings.path=QFileInfo(args[4]).absoluteFilePath();
    if(renderOnly){
        const auto mode=args[6];
        if(mode!="normal" && mode!="fast" && mode!="no-faststart") return 2;
        settings.fastEncode=mode=="fast";
        settings.fastStart=mode!="no-faststart";
        settings.profileStages=true;
    }
    av_log_set_level(AV_LOG_ERROR);
    QElapsedTimer clock;
    if(!renderOnly){
        Compositor comp(true);
        clock.start();
        comp.compose(p,settings.start,960,540);
        fprintf(stderr,"Initial seek: %lld ms\n",clock.elapsed());
        clock.restart();
        int late=0;
        for(int i=1;i<=frames;++i) {
            auto before=clock.nsecsElapsed();
            comp.compose(p,settings.start+frameToTime(i,p.fps),960,540);
            if(clock.nsecsElapsed()-before>16666667) ++late;
        }
        fprintf(stderr,"Preview composition 960x540: %.2f fps, %d/%d over budget\n",frames*1e9/clock.nsecsElapsed(),late,frames);
    }
    if(!renderOnly){
        QEventLoop loop;
        PlaybackEngine engine;
        engine.setPreviewSize(960,540);
        auto silent=std::make_shared<ProjectData>(p);
        for(auto& tr:silent->tracks) if(tr.type==TrackType::Audio) tr.mute=true;
        engine.setProject(silent);
        int delivered=0, reversed=0;
        qint64 last=-1;
        bool started=false;
        QObject::connect(&engine,&PlaybackEngine::frameReady,&loop,[&](QImage,qint64 t){
            if(!started){
                started=true;
                engine.play(settings.start,1,false,0,0);
                return;
            }
            if(t>=settings.end){loop.quit();return;}
            if(t<=last) ++reversed;
            last=t;
            ++delivered;
        });
        engine.requestFrame(settings.start);
        QTimer::singleShot(seconds*1000+7000,&loop,&QEventLoop::quit);
        loop.exec();
        engine.stop();
        fprintf(stderr,"Playback frames delivered: %d/%d, out of order: %d\n",delivered,frames,reversed);
    }
    Renderer job(std::make_shared<ProjectData>(p),settings);
    bool ok=false;
    qint64 finalizeMs=0;
    QObject::connect(&job,&Renderer::finalizing,[&]{finalizeMs=clock.elapsed();});
    QObject::connect(&job,&Renderer::done,[&](bool success,QString message){
        ok=success;
        if(!success) fprintf(stderr,"%s",qPrintable(message));
    });
    clock.restart();
    if(renderOnly){
        RenderUsage usage;
        QEventLoop loop;
        QTimer telemetry;
        QObject::connect(&telemetry,&QTimer::timeout,&loop,[&]{
            fprintf(stderr,"%s\n",qPrintable(usage.sample()));
        });
        QObject::connect(&job,&Renderer::done,&loop,&QEventLoop::quit);
        telemetry.start(2000);
        job.start();
        loop.exec();
    }else job.start();
    job.wait();
    const auto elapsed=clock.elapsed();
    fprintf(stderr,"Render: %lld ms total, %lld ms finalizing, %.2f fps\n",
        elapsed, finalizeMs>0?elapsed-finalizeMs:0, frames*1e9/clock.nsecsElapsed());
    return ok?0:8;
}
