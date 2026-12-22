#include "ProxyQueue.h"
#include "ui/Language.h"
#include "MediaProbe.h"
#include <QDir>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QStorageInfo>
#include <QUuid>

ProxyQueue::ProxyQueue(QString path):folder(path) {
    connect(&worker,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
            this,[this](int code,QProcess::ExitStatus state){finish(!code && state==QProcess::NormalExit);});
    connect(&worker,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if(e==QProcess::FailedToStart) finish(false);
    });
    worker.setStandardErrorFile(QProcess::nullDevice());
    connect(&worker,&QProcess::readyReadStandardOutput,this,[this]{
        while(worker.canReadLine()){
            auto line=worker.readLine();
            if(line.startsWith("out_time_us=") && duration>0){
                percent=std::clamp(int(100.0*line.mid(12).trimmed().toLongLong()/duration),0,99);
                if(progress) progress();
            }
        }
    });
}

ProxyQueue::~ProxyQueue(){
    worker.disconnect(this);
    if(worker.state()!=QProcess::NotRunning){worker.kill();worker.waitForFinished();}
    if(!partial.isEmpty()) QFile::remove(partial);
}

void ProxyQueue::sync(const ProjectData& project,bool enabled){
    wanted.clear();
    durations.clear();
    ready.clear();
    if(!enabled) failed.clear();
    if(enabled) for(const auto& m:project.media){
        if(!m.hasVideo || m.isImage || std::max(m.width,m.height)<3840) continue;
        QFileInfo info(m.path);
        QByteArray key=info.absoluteFilePath().toUtf8()+'|'+QByteArray::number(info.size())+'|'
                       +QByteArray::number(info.lastModified().toMSecsSinceEpoch());
        if (m.hasVideoOrientation) key += "|display-orientation";
        auto id=QCryptographicHash::hash(key,QCryptographicHash::Sha256).toHex();
        auto path=folder+"/"+id+".mp4";
        wanted.insert(m.path,path);
        durations.insert(m.path,m.duration);
        if(QFileInfo(path).size()>0) ready.insert(m.path,path);
    }
    if(!source.isEmpty() && wanted.value(source)!=destination) worker.kill();
    startNext();
}

void ProxyQueue::startNext(){
    if(!source.isEmpty()) return;
    for(auto it=wanted.cbegin();it!=wanted.cend();++it){
        if(ready.contains(it.key()) || failed.contains(it.value())) continue;
        if(!QDir().mkpath(folder) || QStorageInfo(folder).bytesAvailable()<1024LL*1024*1024){
            failed.insert(it.value());
            continue;
        }
        source=it.key();
        destination=it.value();
        partial=folder+"/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".tmp.mp4";
        percent=0;
        duration=durations.value(source);
        QStringList args={"-nostdin","-v","error","-progress","pipe:1","-threads","3","-i",source,
             "-map","0:V:0","-an","-sn","-dn","-vf","scale=960:960:force_original_aspect_ratio=decrease:force_divisible_by=2",
             "-fps_mode","passthrough","-threads","2"};
        if(avcodec_find_encoder_by_name("libx264"))
            args << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "21";
        else
            args << "-c:v" << "libopenh264" << "-b:v" << "3M";
        args << "-g" << "30" << "-pix_fmt" << "yuv420p" << "-fs" << "768M" << "-n" << partial;
        worker.start(QCoreApplication::applicationDirPath()+"/ffmpeg.exe",args);
        break;
    }
}

void ProxyQueue::finish(bool success){
    if(source.isEmpty()) return;
    if(wanted.value(source)==destination){
        MediaInfo info;
        if(success && MediaProbe::probe(partial,info) && info.hasVideo &&
           std::abs(info.duration-duration)<250000 &&
           (QFile::rename(partial,destination) || QFileInfo(destination).size()>0))
            ready.insert(source,destination);
        else failed.insert(destination);
    }
    QFile::remove(partial);
    partial.clear();
    source.clear();
    startNext();
    if(changed) changed();
}

void ProxyQueue::apply(ProjectData& snapshot) const {
    for(auto& media:snapshot.media) media.proxyPath=ready.value(media.path);
}

QString ProxyQueue::status() const {
    if(wanted.empty()) return {};
    if(!source.isEmpty()) return QString("Proxy %1/%2 · %3 %").arg(ready.size()+1).arg(wanted.size()).arg(percent);
    if(ready.size()!=wanted.size()) return QString(Ui::text("Proxies %1/%2 · resto con originales")).arg(ready.size()).arg(wanted.size());
    return QString(Ui::text("Proxies listos · %1")).arg(ready.size());
}
