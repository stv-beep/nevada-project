#include <QApplication>
#include "Benchmark.h"
#include <QIcon>
#include "ui/TaskbarIdentity.h"
#include "ui/MainWindow.h"
#include "ui/Language.h"
#include "ui/Theme.h"
#include "core/Document.h"
#include "engine/Renderer.h"
#include "engine/AudioMixer.h"
#include "engine/Compositor.h"
#include "media/MediaProbe.h"
#include <QFile>
#include <QJsonDocument>
#include <QTimer>
#include <QMouseEvent>
#include <QMenu>
#include <QDialog>
#include <QPlainTextEdit>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QDir>
#include <QAction>
#include <set>
#include "ui/TimelineWidget.h"

static int smokeTest(const QStringList& args) {
    if(args.size()!=5 || QFile::exists(args[3])) return 2;
    bool available=false;
    for(auto option:Renderer::availableEncoders())
        if(option.name==args[4]) available=true;
    if(!available) return 8;
    Document d;
    {
        Document tracks;
        tracks.addTrack(TrackType::Video);
        tracks.addTrack(TrackType::Audio);
        std::set<QRgb> colors;
        for (const auto& track : tracks.data.tracks) {
            if (!track.color.isValid() || !colors.insert(track.color.rgb()).second) return 95;
        }
        const int id = tracks.data.tracks.front().id;
        const auto color = tracks.data.tracks.front().color;
        tracks.moveTrack(id, int(tracks.data.tracks.size()) - 1);
        auto saved = ProjectData::fromJson(tracks.data.toJson());
        if (saved.tracks.back().id != id || saved.tracks.back().color != color) return 96;
        for (auto& track : saved.tracks) track.color = QColor();
        const auto legacyTracks = ProjectData::fromJson(saved.toJson());
        if (!legacyTracks.tracks.front().color.isValid() ||
            legacyTracks.tracks.front().color == legacyTracks.tracks[1].color) return 97;
    }
    auto smoothing=d.data.toJson();
    smoothing.remove("smoothGaps");
    if(d.data.smoothGaps || ProjectData::fromJson(smoothing).smoothGaps) return 69;
    smoothing["smoothGaps"]=true;
    if(!ProjectData::fromJson(smoothing).smoothGaps) return 70;
    MediaInfo m;
    if(!MediaProbe::probe(args[2],m) || !m.hasVideo || !m.hasAudio) return 3;
    m.id=d.data.newId();
    d.data.media.push_back(m);
    d.addMediaToTimeline(m.id,0,d.selectedTrackId);
    using Edge=Document::Edge;
    const int video=d.data.tracks[0].events.front().id;
    const int audio=d.data.tracks[1].events.front().id;
    const int videoTrack=d.data.tracks[0].id, audioTrack=d.data.tracks[1].id;
    {
        const auto before = d.data.toJson();
        const QColor custom("#c37036");
        d.setTrackColor(videoTrack, custom);
        if (d.data.findTrack(videoTrack)->color != custom || d.data.findTrack(audioTrack)->color == custom) return 98;
        d.setTrackColor(videoTrack, custom, d.findEvent(video)->groupId);
        const auto saved = ProjectData::fromJson(d.data.toJson());
        if (saved.tracks[0].color != custom || saved.tracks[1].color != custom) return 99;
        d.undoEdit();
        d.undoEdit();
        if (d.data.toJson() != before) return 100;
    }
    d.addTrack(TrackType::Video);
    int targetVideo=d.selectedTrackId;
    d.addTrack(TrackType::Audio);
    int targetAudio=d.selectedTrackId;
    d.moveSelectedBy(100000,videoTrack,targetVideo);
    if(!d.data.findTrack(videoTrack)->events.empty() || d.data.findTrack(targetVideo)->events.size()!=1 ||
       d.findEvent(audio)->start!=100000 || d.findEvent(video)->start!=100000) return 20;
    d.moveSelectedBy(0,audioTrack,targetAudio);
    if(d.data.findTrack(targetAudio)->events.size()!=1) return 21;
    d.moveSelectedBy(500000,targetAudio,videoTrack);
    if(d.findEvent(audio)->start!=100000) return 22;
    for(int i=0;i<4;++i) d.undoEdit();
    if(d.data.tracks.size()!=2 || d.findEvent(video)->start!=0) return 23;
    {
        Document clips;
        clips.data = d.data;
        const int first = clips.findEvent(video)->groupId;
        const int second = clips.addMediaToTimeline(m.id,kSecond,videoTrack);
        const int v2 = clips.data.tracks[0].events.back().id;
        const int a2 = clips.data.tracks[1].events.back().id;
        clips.deselectAll();
        if (clips.ungroupSelected()) return 40;
        clips.selectAll();
        if (clips.ungroupSelected()) return 41;
        clips.selectWithGroup(a2,false);
        clips.selectWithGroup(video,true);
        if (!clips.ungroupSelected() || clips.selectedCount()!=1 || !clips.findEvent(video)->selected ||
            clips.findEvent(video)->groupId || clips.findEvent(audio)->groupId ||
            clips.findEvent(v2)->groupId!=second || clips.findEvent(a2)->groupId!=second) return 42;
        if (clips.ungroupSelected()) return 43;
        clips.deleteSelected();
        if (clips.findEvent(video) || !clips.findEvent(audio)) return 44;
        clips.undoEdit();
        clips.undoEdit();
        if (!first || clips.findEvent(video)->groupId!=first || clips.findEvent(audio)->groupId!=first) return 45;
        clips.selectWithGroup(audio,false);
        if (!clips.ungroupSelected()) return 46;
        clips.moveSelectedBy(100000);
        if (clips.findEvent(audio)->start!=100000 || clips.findEvent(video)->start!=0) return 47;
    }
    // Two opaque video tracks must swap priority in both preview and render.
    {
        Document stack;
        stack.data.media.push_back(m);
        stack.data.nextId=m.id+1;
        int bottom=stack.data.tracks.front().id;
        stack.addMediaToTimeline(m.id,0,bottom);
        stack.addTrack(TrackType::Video);
        int upper=stack.selectedTrackId;
        stack.addMediaToTimeline(m.id,0,upper);
        auto topId=stack.data.findTrack(upper)->events.front().id;
        auto lowerId=stack.data.findTrack(bottom)->events.front().id;
        Compositor probe(false);
        auto front=[&]{
            auto layers=probe.layersAt(stack.data,0,960,540);
            return layers.size()==1?layers.front().event->id:0;
        };
        if(front()!=topId) return 24;
        stack.moveTrack(bottom,0);
        if(front()!=lowerId || ProjectData::fromJson(stack.data.toJson()).tracks.front().id!=bottom) return 25;
        stack.undoEdit();
        if(front()!=topId) return 26;
        stack.redoEdit();
        if(front()!=lowerId) return 27;
        stack.deleteSelectedTrack();
        if(front()!=topId) return 28;
        stack.undoEdit();
        if(front()!=lowerId) return 29;
        stack.findEvent(lowerId)->pan[0].values[Framing::Zoom]=150;
        if(front()!=lowerId) return 60;
        stack.findEvent(lowerId)->pan[0].values[Framing::X]=40;
        if(probe.layersAt(stack.data,0,960,540).size()!=2) return 61;
        stack.findEvent(lowerId)->pan.clear();
        stack.setEventGain(lowerId,0.5);
        auto blend=probe.layersAt(stack.data,0,960,540);
        if(blend.size()!=2 || blend.back().opacity!=0.5) return 48;
        stack.setEventGain(lowerId,0.);
        if(front()!=topId) return 49;
        stack.undoEdit();
        if(stack.findEvent(lowerId)->gain!=0.5) return 50;
    }
    {
        auto peak=[&]{
            AudioMixer mixer;
            float samples[8192];
            mixer.mix(d.data,0,4096,samples);
            float result=0;
            for(float sample:samples) result=std::max(result,std::abs(sample));
            return result;
        };
        const float full=peak();
        d.setEventGain(audio,0.5);
        if(full<=0 || std::abs(peak()-full*0.5f)>0.0001f || d.findEvent(video)->gain!=1.) return 52;
        d.setEventGain(audio,0.);
        if(peak()!=0) return 53;
        d.undoEdit();
        d.undoEdit();
    }
    {
        AudioMixer mixer;
        auto testMix = d.data;
        auto& audioTrack = testMix.tracks[1];
        float samples[8192];
        StereoPeak normal;
        mixer.mix(testMix, 0, 4096, samples, &normal);
        if (normal.left <= 0 || normal.right <= 0 || normal.clipped()) return 90;
        Document volume;
        volume.data = testMix;
        volume.addTrack(TrackType::Audio);
        const auto trackId = audioTrack.id;
        const double factor = std::pow(10.0, 6.0 / 20);
        volume.setTrackVolumeDb(trackId, 6.0);
        StereoPeak boosted;
        AudioMixer(volume.data.sampleRate).mix(volume.data, 0, 4096, samples, &boosted);
        const auto roundTrip = ProjectData::fromJson(volume.data.toJson());
        if (std::abs(boosted.left - normal.left * factor) > 0.0001 ||
            std::abs(boosted.right - normal.right * factor) > 0.0001 ||
            volume.data.tracks.back().level != 1.0 || volume.findEvent(audio)->gain != 1.0 ||
            std::abs(roundTrip.tracks[1].level - factor) > 0.0001) {
            qWarning("Track volume: normal %f/%f, boosted %f/%f, saved gain %f",
                     normal.left, normal.right, boosted.left, boosted.right, roundTrip.tracks[1].level);
            return 93;
        }
        volume.undoEdit();
        if (volume.data.findTrack(trackId)->level != 1.0) return 94;
        audioTrack.level = 2.0 / std::max(normal.left, normal.right);
        StereoPeak overload;
        mixer.mix(testMix, 0, 4096, samples, &overload);
        if (!overload.clipped() ||
            std::none_of(std::begin(samples), std::end(samples), [](float value) { return std::abs(value) == 1.0f; }) ||
            std::any_of(std::begin(samples), std::end(samples), [](float value) { return std::abs(value) > 1.0f; }))
            return 91;
        audioTrack.mute = true;
        StereoPeak silence;
        mixer.mix(testMix, 0, 4096, samples, &silence);
        if (silence.left != 0 || silence.right != 0) return 92;
    }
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
    // Two source-relative keys on the second shot reveal black at the left edge.
    auto& shot=p.tracks[0].events.back();
    shot.pan[shot.offset]=Framing{};
    shot.pan[shot.offset+shot.length].values={80,15,0,10,0,0,0};
    auto mid=shot.framingAt(shot.offset+shot.length/2);
    if(mid.values[Framing::Zoom]!=90 || mid.values[Framing::X]!=7.5) return 54;
    Document split;
    split.data=p;
    split.setCursor(800000);
    split.splitAtCursor();
    auto restored=ProjectData::fromJson(split.data.toJson());
    const auto& tail=restored.tracks[0].events.back();
    if(tail.start!=800000 || tail.pan!=shot.pan ||
       !(tail.framingAt(tail.offset)==shot.framingAt(shot.offset+800000-shot.start))) return 55;
    auto checkFrame=[](const QImage& img){
        if(img.isNull()) return false;
        auto light=[&](int x){return qGray(img.pixel(x,img.height()/2));};
        return light(img.width()/4)<12 && light(img.width()*3/4)>24;
    };
    if(!checkFrame(comp.compose(p,950000,960,540))) return 56;
    const ClipColor correction{25, 10, -100, 15};
    p.tracks.front().events.front().color = correction;
    const auto colorRoundTrip = ProjectData::fromJson(p.toJson());
    if (!(colorRoundTrip.tracks.front().events.front().color == correction) ||
        !colorRoundTrip.tracks.front().events.back().color.isNeutral() ||
        !colorRoundTrip.tracks[1].events.front().color.isNeutral()) return 83;
    {
        Document colors;
        colors.data = p;
        const auto sourceId = colors.data.tracks.front().events.front().id;
        auto& target = colors.data.tracks.front().events.back();
        target.selected = true;
        const int targetId = target.id;
        Event duplicate = target;
        duplicate.id = colors.data.newId();
        colors.data.tracks.front().events.push_back(duplicate);
        auto& audioTarget = colors.data.tracks[1].events.front();
        audioTarget.selected = true;
        const int audioId = audioTarget.id;
        colors.copyClipColor(sourceId);
        colors.pasteClipColor(targetId);
        if (!(colors.findEvent(targetId)->color == correction) ||
            !(colors.findEvent(duplicate.id)->color == correction) ||
            !colors.findEvent(audioId)->color.isNeutral()) return 88;
        colors.undoEdit();
        if (!colors.findEvent(targetId)->color.isNeutral() ||
            !colors.findEvent(duplicate.id)->color.isNeutral()) return 89;
    }
    auto chroma = [](const QImage& image) {
        int maxChroma = 0;
        if (image.isNull()) return -1;
        for (int y = 8; y < image.height(); y += 16) {
            for (int x = 8; x < image.width(); x += 16) {
                const QRgb pixel = image.pixel(x, y);
                const auto [low, high] = std::minmax({qRed(pixel), qGreen(pixel), qBlue(pixel)});
                maxChroma = std::max(maxChroma, high - low);
            }
        }
        return maxChroma;
    };
    if (chroma(comp.compose(p, 300000, 960, 540)) != 0 ||
        chroma(comp.compose(p, 950000, 960, 540)) < 60) return 84;
    RenderSettings settings;
    settings.encoder=args[4];
    settings.path=args[3];
    settings.end=p.duration();
    Renderer render(std::make_shared<ProjectData>(p),settings);
    bool ok=false;
    bool reportedLastFrame=false;
    QObject::connect(&render,&Renderer::progress,
        [&](int frame,int total,double,qint64 timelineTime,int layers,bool cpuComposition){
            if(frame==total && total==60)
                reportedLastFrame=timelineTime==frameToTime(59,settings.fps) && layers==1 && cpuComposition;
        });
    QObject::connect(&render,&Renderer::done,[&](bool success,QString message){
        ok=success;
        if(!ok) qWarning("%s",qPrintable(message));
    });
    render.start();
    render.wait();
    if(!ok) return 7;
    if(!reportedLastFrame) return 68;
    VideoDecoder output;
    if(!output.open(args[3],false) || !checkFrame(output.frameAt(950000,960,540))) return 57;
    const int renderedChroma = chroma(output.frameAt(300000, 960, 540));
    if (renderedChroma < 0 || renderedChroma > 8) return 85;
    p.tracks.front().events.front().color = {};
    Document titles;
    titles.data=p;
    TitleStyle style;
    style.text="Nevada\nEdición";
    style.color=QColor("#fa20b0");
    style.y=48;
    style.size=15;
    const int titleId=titles.addTitle(0,titles.data.tracks.front().id,style);
    if(titles.data.tracks.size()!=3 || !titles.findEvent(titleId)->title) return 71;
    titles.editEdge(titleId,Edge::End,kSecond/2);
    titles.editEdge(titleId,Edge::FadeIn,kSecond/10);
    if(titles.findEvent(titleId)->length!=kSecond/2 || titles.findEvent(titleId)->fadeIn!=kSecond/10) return 72;
    auto withTitle=ProjectData::fromJson(titles.data.toJson());
    if(!withTitle.tracks.front().events.front().title ||
       !(*withTitle.tracks.front().events.front().title==style)) return 73;
    withTitle.media=p.media;
    withTitle.fillFrame=true;
    auto hasTitlePixels=[](const QImage& image){
        if(image.isNull()) return false;
        int marked=0;
        for(int y=image.height()/4;y<image.height()*3/4;y+=2){
            for(int x=image.width()/4;x<image.width()*3/4;x+=2){
                QRgb c=image.pixel(x,y);
                if(qRed(c)>215 && qGreen(c)<65 && qBlue(c)>135 && qBlue(c)<210 && ++marked>=30)
                    return true;
            }
        }
        return false;
    };
    if(comp.layersAt(withTitle,0,1080,1920).size()!=0 ||
       comp.layersAt(withTitle,150000,1080,1920).size()!=2 ||
       !hasTitlePixels(comp.compose(withTitle,150000,540,960))) return 74;
    p.fillFrame=true;
    p.tracks[0].events.front().fadeIn=0;
    for(const auto& preset:outputPresets()){
        if(preset.width>preset.height) continue;
        auto rect=fitRect(m.width,m.height,preset.width,preset.height,true);
        if(!rect.contains(QRect(0,0,preset.width,preset.height)) || rect.center().x()!=preset.width/2-1) return 62;
        QString path=args[3]+QString(".%1x%2-%3").arg(preset.width).arg(preset.height).arg(preset.fps);
        if(preset.still()){
            path+=".png";
            auto image=comp.compose(withTitle,150000,preset.width,preset.height);
            if(QFile::exists(path) || !image.save(path) || QImage(path).size()!=QSize(3000,3000) ||
               !hasTitlePixels(QImage(path))) return 63;
            continue;
        }
        preset.apply(settings);
        settings.path=path+".mp4";
        settings.end=200000;
        if(QFile::exists(settings.path)) return 64;
        const bool includeTitle=preset.width==1080 && preset.height==1920 && preset.fps==60;
        Renderer sample(std::make_shared<ProjectData>(includeTitle?withTitle:p),settings);
        bool success=false;
        QObject::connect(&sample,&Renderer::done,[&](bool result,QString){success=result;});
        sample.start();
        sample.wait();
        if(!success) return 65;
        VideoDecoder decoded;
        if(!decoded.open(settings.path,false) || decoded.width()!=preset.width || decoded.height()!=preset.height) return 66;
        auto frame=decoded.frameAt(100000,180,180);
        if(frame.isNull() || qGray(frame.pixel(90,10))<15) return 67;
        if(includeTitle && !hasTitlePixels(decoded.frameAt(150000,540,960))) return 75;
    }
    return 0;
}

static int orientationTest(const QStringList& args) {
    if (args.size() != 7 || QFile::exists(args[4]) || QFile::exists(args[4]+".pan.mp4")) return 2;
    const QImage expected(args[3]);
    MediaInfo media;
    if (expected.isNull() || !MediaProbe::probe(QFileInfo(args[2]).absoluteFilePath(), media) ||
        !media.hasVideoOrientation || QSize(media.width, media.height) != QSize(2160, 3840)) return 3;
    auto matches = [&](const QImage& image) {
        if (image.size() != expected.size()) return false;
        int error = 0, samples = 0;
        for (int y = 8; y < image.height(); y += 16) {
            for (int x = 8; x < image.width(); x += 16) {
                const QRgb a = image.pixel(x, y), b = expected.pixel(x, y);
                error += std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b));
                samples += 3;
            }
        }
        return samples > 0 && error < 24 * samples;
    };
    Document doc;
    media.id = doc.data.newId();
    doc.data.media.push_back(media);
    doc.addMediaToTimeline(media.id, 0, doc.selectedTrackId);
    const auto size = expected.size();
    Compositor compositor(false);
    if (!matches(compositor.compose(doc.data, 0, size.width(), size.height()))) return 4;

    QEventLoop waiting;
    ProxyQueue proxies(QDir::current().filePath("portrait-proxies"));
    proxies.changed = [&] { if (!proxies.lookup(media.path).isEmpty()) waiting.quit(); };
    proxies.sync(doc.data, true);
    if (proxies.lookup(media.path).isEmpty()) {
        QTimer::singleShot(20000, &waiting, &QEventLoop::quit);
        waiting.exec();
    }
    ProjectData preview = doc.data;
    proxies.apply(preview);
    MediaInfo proxy;
    if (preview.media.front().proxyPath.isEmpty() || !MediaProbe::probe(preview.media.front().proxyPath, proxy) ||
        proxy.hasVideoOrientation || QSize(proxy.width, proxy.height) != QSize(540, 960)) return 5;
    Compositor proxyCompositor(false);
    if (!matches(proxyCompositor.compose(preview, 0, size.width(), size.height()))) return 6;

    RenderSettings settings;
    settings.width = size.width();
    settings.height = size.height();
    settings.path = QFileInfo(args[4]).absoluteFilePath();
    settings.encoder = args[5];
    settings.end = frameToTime(6, settings.fps);
    auto verifyRender = [&](const ProjectData& project) {
        Renderer renderer(std::make_shared<ProjectData>(project), settings);
        bool ok = false;
        QObject::connect(&renderer, &Renderer::done, [&](bool success, QString) { ok = success; });
        renderer.start();
        renderer.wait();
        VideoDecoder output;
        return ok && output.open(settings.path, false) && matches(output.frameAt(0, size.width(), size.height()));
    };
    if (!verifyRender(doc.data)) return 7;

    auto manual = doc.data;
    MediaInfo landscape;
    if (!MediaProbe::probe(QFileInfo(args[6]).absoluteFilePath(), landscape) || landscape.hasVideoOrientation)
        return 8;
    landscape.id = media.id;
    manual.media.front() = landscape;
    auto& clip = manual.tracks.front().events.front();
    clip.pan[0].values[Framing::Rotation] = -90;
    clip.pan[400000] = Framing{};
    const auto restored = ProjectData::fromJson(manual.toJson());
    if (restored.tracks.front().events.front().pan != clip.pan ||
        clip.framingAt(200000).values[Framing::Rotation] != -45) return 9;
    Compositor manualCompositor(false);
    if (!matches(manualCompositor.compose(manual, 0, size.width(), size.height()))) return 10;
    settings.path += ".pan.mp4";
    if (!verifyRender(manual)) return 11;
    return 0;
}

int main(int argc,char** argv){
    // Use the same taskbar identity when started directly or through a project file.
    TaskbarIdentity::setProcessIdentity();
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc,argv);
    app.setApplicationName("Nevada");
    app.setApplicationVersion(NEVADA_VERSION);
    app.setWindowIcon(QIcon(":/branding/icon.png"));
    Ui::initializeLanguage(app);
    Theme::apply(app);
    if(app.arguments().value(1)=="--smoke-test") return smokeTest(app.arguments());
    if(app.arguments().value(1)=="--orientation-test") return orientationTest(app.arguments());
    if(app.arguments().value(1)=="--benchmark" || app.arguments().value(1)=="--benchmark-render")
        return benchmark(app.arguments());
    const auto args=app.arguments();
    const QString projectPath=args.size()==2 && !args[1].startsWith('-')?args[1]:QString();
    MainWindow window(projectPath.isEmpty());
    TaskbarIdentity taskbar(reinterpret_cast<HWND>(window.winId()));
    if(app.arguments().value(1)=="--ui-test"){
        const auto args=app.arguments();
        if((args.size()!=4 && args.size()!=5) || QFile::exists(args[3])) return 2;
        if(!taskbar.configured()) return 81;
        window.show();
        auto timeline=window.findChild<QWidget*>("timeline");
        if(!timeline) return 3;
        auto editor=static_cast<TimelineWidget*>(timeline);
        editor->importFiles({args[2]},0,0,false);
        editor->zoom(10,180);
        auto dragOn=[](QWidget* target,QPoint from,QPoint to,Qt::KeyboardModifiers modifiers){
            QMouseEvent press(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton,modifiers);
            QMouseEvent move(QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton,modifiers);
            QMouseEvent release(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton,modifiers);
            QApplication::sendEvent(target,&press);
            QApplication::sendEvent(target,&move);
            QApplication::sendEvent(target,&release);
        };
        Document scrubDoc;
        TimelineWidget scrubWidget(scrubDoc);
        scrubWidget.pause=[]{};
        scrubWidget.resize(640,200);
        scrubDoc.setLoop(0,kSecond);
        dragOn(&scrubWidget,{190,10},{218,10},Qt::NoModifier);
        if(scrubDoc.cursor!=kSecond/2 || scrubDoc.loopStart!=0 || scrubDoc.loopEnd!=kSecond) return 82;
        // Grab the line inside a track, a few pixels off center.
        dragOn(&scrubWidget,{221,85},{221,85},Qt::NoModifier);
        if(scrubDoc.cursor!=kSecond/2) return 85;
        dragOn(&scrubWidget,{221,85},{251,85},Qt::NoModifier);
        if(scrubDoc.cursor!=900000 || scrubDoc.loopStart!=0 || scrubDoc.loopEnd!=kSecond) return 84;
        dragOn(&scrubWidget,{195,10},{225,10},Qt::ShiftModifier);
        if(scrubDoc.loopStart!=200000 || scrubDoc.loopEnd!=600000) return 83;
        auto drag=[&](QPoint from,QPoint to){
            dragOn(editor,from,to,Qt::NoModifier);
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
        // Exercise the right-click menu and a real header drag, then restore the edit.
        auto menuAction=[&](const QString& name,QPoint point=QPoint(60,60)){
            bool found=false;
            QTimer::singleShot(0,editor,[&]{
                auto menu=editor->findChild<QMenu*>();
                if(!menu) return;
                for(auto action:menu->actions()) if(action->text()==Ui::text(name)){
                    if(name=="Añadir texto…" || name=="Editar texto…") QTimer::singleShot(0,editor,[&]{
                        auto dialog=editor->findChild<QDialog*>("titleEditor");
                        if(!dialog) return;
                        if(auto text=dialog->findChild<QPlainTextEdit*>("titleText")){
                            text->setPlainText(name=="Añadir texto…"?"Nevada":"Edición");
                            if(name=="Editar texto…") dialog->grab().save("titles.png");
                            dialog->accept();
                        }else dialog->reject();
                    });
                    action->trigger();
                    found=true;
                    break;
                }
                menu->close();
            });
            QContextMenuEvent rightClick(QContextMenuEvent::Mouse,point,editor->mapToGlobal(point));
            QApplication::sendEvent(editor,&rightClick);
            return found;
        };
        if(!menuAction("Añadir pista de vídeo")) return 30;
        drag({100,60},{100,138});
        auto backup=window.findChild<QAction*>("backupNow");
        backup->trigger();
        QDir recovery("data/recovery");
        auto files=recovery.entryList({"*.nevada"},QDir::Files,QDir::Time);
        if(files.isEmpty()) return 31;
        QFile saved(recovery.filePath(files.first()));
        if(!saved.open(QIODevice::ReadOnly)) return 32;
        auto project=ProjectData::fromJson(QJsonDocument::fromJson(saved.readAll()).object());
        saved.close();
        if(project.tracks.size()!=3 || project.tracks[0].events.size()!=2 ||
           project.tracks[1].type!=TrackType::Video || !project.tracks[1].events.empty()) return 33;
        if(!menuAction("Bajar pista") || !menuAction("Eliminar pista")) return 34;
        // The audio is already highlighted by the video click. U must follow the second click.
        auto triggerShortcut=[&](const QString& key){
            for(auto action:window.findChildren<QAction*>())
                if(action->shortcut()==QKeySequence(key)){ action->trigger(); return true; }
            return false;
        };
        drag({570,80},{570,80});
        drag({585,163},{585,163});
        if(!triggerShortcut("U")) return 35;
        drag({555,163},{580,163});
        drag({350,67},{350,88});
        drag({350,145},{350,187});
        bool openedPanCrop = false;
        QTimer panEdit;
        panEdit.setSingleShot(true);
        QObject::connect(&panEdit, &QTimer::timeout, editor, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto* zoom = dialog->findChild<QDoubleSpinBox*>("panField0");
            auto* rotation = dialog->findChild<QDoubleSpinBox*>("panField"+QString::number(Framing::Rotation));
            auto* time = dialog->findChild<QSlider*>("panTime");
            auto* canvas = dialog->findChild<QWidget*>("panCanvas");
            if (!zoom || !rotation || !canvas || !time) { dialog->reject(); return; }
            time->setValue(0);
            zoom->setValue(110);
            dragOn(canvas, {100,100}, {70,100}, Qt::ControlModifier);
            openedPanCrop = rotation->value() == -30;
            time->setValue(time->maximum());
            zoom->setValue(145);
            dragOn(canvas, {100,100}, {160,100}, Qt::ControlModifier);
            openedPanCrop = openedPanCrop && rotation->value() == 30;
            dialog->grab().save("pan.png");
            dialog->accept();
        });
        const Time visibleEnd = std::min(project.tracks[0].events[0].end(), project.tracks[0].events[1].start);
        const QPoint cropButton(180+int(toSeconds(visibleEnd)*750)-20, 98);
        panEdit.start(0);
        drag(cropButton, cropButton);
        if (!openedPanCrop) return 58;
        backup->trigger();
        if(!saved.open(QIODevice::ReadOnly)) return 36;
        auto detached=ProjectData::fromJson(QJsonDocument::fromJson(saved.readAll()).object());
        saved.close();
        if(detached.tracks.size()!=2 || detached.tracks[0].events.size()!=2 ||
           detached.tracks[1].events.size()!=2) return 37;
        const auto& videos=detached.tracks[0].events;
        const auto& audios=detached.tracks[1].events;
        if(!videos[0].groupId || videos[0].groupId!=audios[0].groupId ||
           videos[1].groupId || audios[1].groupId || videos[1].start!=project.tracks[0].events[1].start ||
           audios[1].start<=videos[1].start) return 38;
        if(videos[0].gain!=0.5 || audios[0].gain!=0. || videos[1].gain!=1. || audios[1].gain!=1.) return 51;
        if(videos[0].pan.size()!=2 || videos[0].pan.rbegin()->second.values[0]!=145 ||
           videos[0].pan.begin()->second.values[Framing::Rotation]!=-30 ||
           videos[0].pan.rbegin()->second.values[Framing::Rotation]!=30 ||
           !audios[0].pan.empty() || !videos[1].pan.empty()) return 59;
        for(int i=0;i<5;++i) if(!triggerShortcut("Ctrl+Z")) return 39;
        if(!menuAction("Añadir texto…") || !menuAction("Editar texto…",{590,82})) return 76;
        backup->trigger();
        if(!saved.open(QIODevice::ReadOnly)) return 77;
        auto titled=ProjectData::fromJson(QJsonDocument::fromJson(saved.readAll()).object());
        saved.close();
        if(titled.tracks.size()!=3 || titled.tracks.front().events.size()!=1) return 78;
        const auto& title=titled.tracks.front().events.front().title;
        if(!title || title->text!="Edición") return 79;
        if(!triggerShortcut("Ctrl+Z") || !triggerShortcut("Ctrl+Z")) return 80;
        backup->trigger();
        window.grab();
        QTimer::singleShot(1800,&window,[&window]{window.grab();});
        QTimer::singleShot(3500,&window,[&window,args]{
            if(!window.grab().save(args[3])){ QApplication::exit(4); return; }
            QApplication::exit(window.verifySession()?0:5);
        });
        return app.exec();
    }
    window.showMaximized();
    if(!projectPath.isEmpty()) window.loadProject(projectPath);
    return app.exec();
}
