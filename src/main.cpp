#include <QApplication>
#include "Benchmark.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "core/Document.h"
#include "engine/Renderer.h"
#include "engine/Compositor.h"
#include "media/MediaProbe.h"
#include <QFile>
#include <QJsonDocument>
#include <QTimer>
#include <QMouseEvent>
#include <QAction>
#include "ui/TimelineWidget.h"

static int smokeTest(const QStringList& args) {
    if(args.size()!=5 || QFile::exists(args[3])) return 2;
    bool available=false;
    for(auto option:Renderer::availableEncoders())
        if(option.name==args[4]) available=true;
    if(!available) return 8;
    Document d;
    MediaInfo m;
    if(!MediaProbe::probe(args[2],m) || !m.hasVideo || !m.hasAudio) return 3;
    m.id=d.data.newId();
    d.data.media.push_back(m);
    d.addMediaToTimeline(m.id,0,d.selectedTrackId);
    using Edge=Document::Edge;
    const int video=d.data.tracks[0].events.front().id;
    const int audio=d.data.tracks[1].events.front().id;
    d.editEdge(video,Edge::Start,kSecond/4);
    for(auto id:{video,audio}){
        auto ev=d.findEvent(id);
        if(ev->start!=250000 || ev->offset!=250000 || ev->end()!=kSecond) return 9;
    }
    d.editEdge(audio,Edge::End,750000);
    if(d.data.duration()!=750000) return 10;
    d.undoEdit();
    if(d.data.duration()!=kSecond || d.findEvent(audio)->end()!=kSecond) return 11;
    d.editEdge(video,Edge::Start,-kSecond);
    if(d.findEvent(audio)->start!=0 || d.findEvent(video)->offset!=0) return 12;
    d.editEdge(audio,Edge::End,2*kSecond);
    if(d.data.duration()!=kSecond) return 13;
    d.editEdge(video,Edge::FadeIn,250000);
    if(d.findEvent(audio)->fadeIn!=0) return 14;
    d.editEdge(audio,Edge::FadeOut,750000);
    d.setCursor(kSecond/2);
    d.splitAtCursor();
    if(d.data.tracks[0].events.size()!=2 || d.selectedCount()!=2) return 4;
    d.deleteSelected();
    if(d.data.duration()!=kSecond/2) return 5;
    d.undoEdit();
    const int right=d.data.tracks[0].events.back().id;
    d.editEdge(video,Edge::End,600000);
    d.editEdge(right,Edge::Start,400000);
    for(const auto& track:d.data.tracks)
        if(overlapDuration(track.events[0],track.events[1])!=200000) return 16;
    auto legacy=d.data.toJson();
    legacy.remove("autoCrossfade");
    if(ProjectData::fromJson(legacy).autoCrossfade) return 17;
    auto p=ProjectData::fromJson(QJsonDocument::fromJson(QJsonDocument(d.data.toJson()).toJson()).object());
    if(p.duration()!=kSecond || p.media.size()!=1 || p.media.front().path!=m.path) return 6;
    if(p.tracks[0].events[0].fadeIn!=250000 || p.tracks[1].events[1].fadeOut!=250000) return 15;
    p.media[0]=m;
    Compositor comp(false);
    auto layers=comp.layersAt(p,500000,1920,1080);
    if(!p.autoCrossfade || layers.size()!=2 || layers.back().opacity!=0.5) return 18;
    p.autoCrossfade=false;
    if(comp.layersAt(p,500000,1920,1080).size()!=1) return 19;
    p.autoCrossfade=true;
    RenderSettings settings;
    settings.encoder=args[4];
    settings.path=args[3];
    settings.end=p.duration();
    Renderer render(std::make_shared<ProjectData>(p),settings);
    bool ok=false;
    QObject::connect(&render,&Renderer::done,[&](bool success,QString message){
        ok=success;
        if(!ok) qWarning("%s",qPrintable(message));
    });
    render.start();
    render.wait();
    return ok?0:7;
}

int main(int argc,char** argv){
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc,argv);
    app.setApplicationName("Nevada");
    app.setApplicationVersion(NEVADA_VERSION);
    Theme::apply(app);
    if(app.arguments().value(1)=="--smoke-test") return smokeTest(app.arguments());
    if(app.arguments().value(1)=="--benchmark") return benchmark(app.arguments());
    MainWindow window;
    if(app.arguments().value(1)=="--ui-test"){
        const auto args=app.arguments();
        if(args.size()!=4 || QFile::exists(args[3])) return 2;
        window.show();
        auto timeline=window.findChild<QWidget*>("timeline");
        if(!timeline) return 3;
        auto editor=static_cast<TimelineWidget*>(timeline);
        editor->importFiles({args[2]},0,0);
        editor->zoom(10,180);
        auto drag=[&](QPoint from,QPoint to){
            QMouseEvent press(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent move(QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(editor,&press);
            QApplication::sendEvent(editor,&move);
            QApplication::sendEvent(editor,&release);
        };
        drag({181,85},{256,85});
        drag({260,48},{410,48});
        drag({924,126},{774,126});
        drag({555,80},{555,80});
        for(auto action:window.findChildren<QAction*>())
            if(action->shortcut()==QKeySequence("S")) action->trigger();
        drag({556,80},{481,80});
        for(auto action:window.findChildren<QAction*>())
            if(action->shortcut()==QKeySequence("M")) action->trigger();
        QTimer::singleShot(1400,&window,[&window,args]{
            QApplication::exit(window.grab().save(args[3])?0:4);
        });
        return app.exec();
    }
    window.showMaximized();
    return app.exec();
}
