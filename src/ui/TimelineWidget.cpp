#include "TimelineWidget.h"
#include "ui/Language.h"
#include "PanCrop.h"
#include "ui/ClipColorEditor.h"
#include "TitleEditor.h"
#include "MediaPoolWidget.h"
#include "Theme.h"
#include <QtWidgets>
#include <cmath>

namespace {
constexpr int gainTop=27, gainRange=42;
constexpr int playheadHitRadius=7;
const QRect trackVolumeBox(83, 34, 86, 39);
constexpr int trackVolumeLeft = 89, trackVolumeRight = 163;
constexpr int trackVolumeY = 60;
int gainY(double gain){
    return gainTop+qRound((1.-std::clamp(gain,0.,1.))*gainRange);
}
QString gainLabel(bool video,double gain){
    if(video) return QString(Ui::text("Opacidad %1 %")).arg(gain*100,0,'f',1);
    if(gain<=0) return Ui::text("Silencio");
    return QString(Ui::text("Volumen %1 % (%2 dB)")).arg(gain*100,0,'f',1).arg(20*std::log10(gain),0,'f',1);
}
double trackVolumeDb(double level) {
    return level > 0 ? 20 * std::log10(level) : -INFINITY;
}
QString trackVolumeLabel(double db) {
    if (!std::isfinite(db)) return QStringLiteral("−∞ dB");
    const auto value = QLocale().toString(db, 'f', 1);
    return (db >= 0.05 ? QStringLiteral("+") : QString()) + value + " dB";
}
int trackVolumePosition(double db) {
    constexpr double low = Document::minTrackVolumeDb;
    constexpr double high = Document::maxTrackVolumeDb;
    const double fraction = (std::clamp(db, low, high) - low) / (high - low);
    return trackVolumeLeft + qRound(fraction * (trackVolumeRight - trackVolumeLeft));
}
}

TimelineWidget::TimelineWidget(Document& doc):d(doc) {
    setAcceptDrops(true);
    setMouseTracking(true);
    zoomTimer.setTimerType(Qt::PreciseTimer);
    zoomTimer.setInterval(12);
    connect(&zoomTimer,&QTimer::timeout,this,[this]{
        double ratio=zoomTarget/scale;
        if(std::abs(ratio-1.)<0.008){
            zoomTimer.stop();
            zoom(ratio,zoomAnchor);
        } else zoom(std::pow(ratio,0.42),zoomAnchor);
    });
    scrubScroll.setInterval(16);
    connect(&scrubScroll,&QTimer::timeout,this,[this]{
        if(!QApplication::mouseButtons().testFlag(Qt::LeftButton)){
            scrubScroll.stop();
            scrubbing=false;
            unsetCursor();
            return;
        }
        const int edge=std::clamp(scrubPointer,head,width()-1);
        const int distance=scrubPointer-edge;
        const int step=std::clamp(distance,-64,64)/4+(distance<0?-1:1);
        scroll=std::max(0,scroll+step);
        scrubTo(scrubPointer);
        update();
    });
    trackScroll.setInterval(140);
    connect(&trackScroll,&QTimer::timeout,this,[this]{
        int rows=std::max(1,(height()-ruler)/row);
        int last=std::max(0,int(d.data.tracks.size())-rows);
        top=std::clamp(top+(dragY<ruler+16?-1:1),0,last);
        positionTrack(dragY);
    });
    waves.sync(d.data);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(540,195);
    connect(&d,&Document::changed,this,[this]{
        drag.reset();
        edits.clear();
        waves.sync(d.data);
        top=std::min(top,std::max(0,int(d.data.tracks.size())-1));
        update();
    });
    connect(&d,&Document::loopChanged,this,[this]{update();});
    connect(&d,&Document::cursorChanged,this,[this]{follow();});
}

Time TimelineWidget::timeAt(int px) const {
    Time t=fromSeconds(std::max(0,px-head+scroll)/scale);
    if(d.snapping){
        auto a=d.prevEditPoint(t), b=d.nextEditPoint(t);
        if(b>t && b-t<t-a) a=b;
        if(std::abs(x(a)-px)<=6) return a;
    }
    return d.snap(t);
}

bool TimelineWidget::playheadHit(QPoint point) const {
    const int px=x(d.cursor);
    return px>=head && px<width() && point.x()>=head &&
           std::abs(point.x()-px)<=playheadHitRadius;
}

void TimelineWidget::startScrub(int px, bool grab) {
    scrubGrabOffset=grab?px-head+scroll-toSeconds(d.cursor)*scale:0;
    scrubbing=true;
    scrubPointer=px;
    setCursor(Qt::SizeHorCursor);
    if(!grab) scrubTo(px);
}

void TimelineWidget::scrubTo(int px) {
    const double edge=std::clamp(px-scrubGrabOffset,double(head),double(width()-1));
    d.setCursor(d.snap(fromSeconds((edge-head+scroll)/scale)));
}

Track* TimelineWidget::trackAt(int y) {
    int i=top+(y-ruler)/row;
    return y>=ruler && i<int(d.data.tracks.size()) ? &d.data.tracks[i] : nullptr;
}

void TimelineWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(),Theme::bg());
    p.fillRect(0,0,width(),ruler,Theme::ruler());
    p.setFont(QFont("Consolas",16));
    p.setPen(QColor("#91caff"));
    p.drawText(0,0,head,ruler,Qt::AlignCenter,formatTimecode(d.cursor,d.data.fps));
    p.setFont(font());
    thumbs.beginFrame();
    int y=ruler;
    for(int i=top;i<int(d.data.tracks.size()) && y<height();++i,y+=row){
        auto& tr=d.data.tracks[i];
        bool video=tr.type==TrackType::Video;
        const QColor color = tr.color.isValid() ? tr.color
            : (video ? Theme::videoEvent() : Theme::audioEvent());
        p.fillRect(0,y,head-1,row-2,tr.id==d.selectedTrackId?Theme::trackHeaderSel():Theme::trackHeader());
        QColor tint = color;
        tint.setAlpha(42);
        p.fillRect(0,y,head-1,row-2,tint);
        p.fillRect(0,y,6,row-2,color);
        p.setPen(Qt::white);
        p.drawText(13,y+23,fontMetrics().elidedText(tr.name,Qt::ElideRight,head-45));
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::textDim());
        for(int k=0;k<6;++k) p.drawEllipse(QPoint(head-22+(k%2)*6,y+14+(k/2)*5),1,1);
        p.setBrush(Qt::NoBrush);
        p.setPen(Qt::white);
        for(int k=0;k<2;++k){
            QRect box(12+35*k,y+37,30,25);
            p.fillRect(box,(k?tr.solo:tr.mute)?Theme::accent():Theme::panel());
            p.drawText(box,Qt::AlignCenter,k?"S":"M");
        }
        if (!video) {
            const double db = tr.id == volumeTrackId && draggedVolumeDb ? *draggedVolumeDb : trackVolumeDb(tr.level);
            const int thumb = trackVolumePosition(db);
            const int unity = trackVolumePosition(0);
            p.drawText(QRect(trackVolumeBox.x(), y + 34, trackVolumeBox.width(), 17),
                       Qt::AlignCenter, trackVolumeLabel(db));
            p.fillRect(trackVolumeLeft, y + trackVolumeY - 2, trackVolumeRight - trackVolumeLeft + 1, 4, Theme::ruler());
            p.fillRect(trackVolumeLeft, y + trackVolumeY - 2, thumb - trackVolumeLeft + 1, 4, color.lighter(155));
            p.fillRect(unity, y + trackVolumeY + 3, 1, 5, Theme::textDim());
            p.fillRect(thumb - 3, y + trackVolumeY - 5, 7, 11,
                       tr.id == volumeTrackId ? Theme::eventSelected() : Theme::text());
        }
        p.fillRect(head,y,width()-head,row-2,video?Theme::trackVideo():Theme::trackAudio());
        tint.setAlpha(16);
        p.fillRect(head,y,width()-head,row-2,tint);
        p.save();
        p.setClipRect(head,y,width()-head,row);
        std::optional<Event> previous;
        std::vector<Event> previewEvents;
        bool transfer=moving && fromTrack!=toTrack && (tr.id==fromTrack || tr.id==toTrack);
        if(transfer){
            for(auto& ev:tr.events) if(tr.id!=fromTrack || !ev.selected) previewEvents.push_back(ev);
            if(tr.id==toTrack) if(auto src=d.data.findTrack(fromTrack))
                for(auto& ev:src->events) if(ev.selected) previewEvents.push_back(ev);
            p.fillRect(head,y,width()-head,row-2,QColor(75,150,255,36));
        }
        for(const auto& original:transfer?previewEvents:tr.events){
            auto match=std::find_if(edits.begin(),edits.end(),[&](const Event& ev){return ev.id==original.id;});
            const Event& ev=match==edits.end()?original:*match;
            Time t=ev.start+(ev.selected?delta:0);
            Event current=ev;
            current.start=t;
            Time overlap=d.data.autoCrossfade && previous && !previous->title && !current.title
                ?overlapDuration(*previous,current):0;
            previous=current;
            QRect box(x(t),y+3,std::max(2,x(t+ev.length)-x(t)),row-8);
            if(box.right()<head || box.left()>=width()){
                if(video && box.right()>=head-width()/2 && box.left()<=width()+width()/2){
                    if(auto source=d.data.findMedia(ev.mediaId)){
                        auto media=*source;
                        if(proxyPath) media.proxyPath=proxyPath(media.path);
                        thumbs.draw(p,media,ev,box.adjusted(2,22,-2,-2),scale,QRect(head,y,width()-head,row));
                    }
                }
                continue;
            }
            const QColor bodyColor = color.darker(150);
            p.fillRect(box, bodyColor);
            p.fillRect(box.x(),box.y(),box.width(),21,color.darker(161));
            p.setPen(QPen(ev.selected?Theme::eventSelected():color.lighter(125),ev.selected?2:1));
            p.drawRect(box.adjusted(1,1,-1,-1));
            auto m=d.data.findMedia(ev.mediaId);
            p.save();
            p.setClipRect(box.adjusted(1,1,-1,-1),Qt::IntersectClip);
            p.setPen(Qt::white);
            QRect title=box.adjusted(10,3,-9,-1);
            QString label;
            QRect badge;
            if(ev.gain!=1. || gainDrag==ev.id){
                label=gainLabel(video,ev.gain);
                int left=std::max(head,box.left())+10;
                int w=fontMetrics().horizontalAdvance(label)+10;
                if(left+w<title.right()){
                    badge=QRect(left,y+5,w,18);
                    title.setLeft(badge.right()+6);
                }
            }
            if(video && title.width()>170){
                p.drawText(title,Qt::AlignRight|Qt::AlignTop,formatTimecode(ev.length,d.data.fps));
                title.adjust(0,0,-94,0);
            }
            const auto name=ev.title?QString(Ui::text("Texto · "))+ev.title->text.simplified():(m?m->fileName():"?");
            p.drawText(title,Qt::AlignLeft|Qt::AlignTop,fontMetrics().elidedText(name,Qt::ElideMiddle,std::max(0,title.width())));
            if(ev.title){
                const int left=std::max(head,box.left())+8;
                const QRect body(left,box.top()+26,std::max(0,box.right()-left-8),box.height()-31);
                p.setPen(ev.title->color);
                p.drawText(body,Qt::AlignLeft|Qt::AlignVCenter,
                           fontMetrics().elidedText(ev.title->text.simplified(),Qt::ElideRight,body.width()));
            } else if(video && m){
                auto media=*m;
                if(proxyPath) media.proxyPath=proxyPath(m->path);
                thumbs.draw(p,media,ev,box.adjusted(2,22,-2,-2),scale,QRect(head,y,width()-head,row));
            }
            else if(m) waves.paint(p,m->path,ev,box.adjusted(0,22,0,-2),scale,color.lighter(175));
            p.setRenderHint(QPainter::Antialiasing);
            for(bool left:{true,false}){
                Time length=left?ev.fadeIn:ev.fadeOut;
                int edge=left?box.left():box.right();
                int tip=length?x(left?t+length:t+ev.length-length):edge+(left?5:-5);
                int yTop=box.top()+5;
                if(length){
                    QPolygon area;
                    area<<QPoint(edge,yTop)<<QPoint(tip,yTop)<<QPoint(edge,box.bottom());
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(0,0,0,95));
                    p.drawPolygon(area);
                    p.setPen(QPen(QColor("#ffce78"),1.5));
                    p.drawLine(edge,box.bottom(),tip,yTop);
                }
                if(box.width()>15){
                    p.setPen(Theme::ruler());
                    p.setBrush(length?Theme::eventSelected():Qt::white);
                    p.drawEllipse(QPoint(tip,yTop),3,3);
                }
            }
            if(overlap){
                QRect area(box.left(),box.top()+21,x(t+overlap)-box.left(),box.height()-21);
                p.fillRect(area,QColor(15,24,36,90));
                p.setPen(QPen(QColor("#ffe3a3"),1.5));
                p.drawLine(area.topLeft(),area.bottomRight());
                p.drawLine(area.bottomLeft(),area.topRight());
            }
            if(box.width()>16){
                const int line=y+gainY(ev.gain);
                const QColor ink=video?QColor("#88dcff"):QColor("#ffce78");
                p.setPen(QPen(QColor(0,0,0,125),3));
                p.drawLine(box.left()+3,line,box.right()-3,line);
                p.setPen(QPen(ink,gainDrag==ev.id?2:1));
                p.drawLine(box.left()+3,line,box.right()-3,line);
                if(!badge.isEmpty()){
                    p.fillRect(badge,QColor("#18212e"));
                    p.drawText(badge,Qt::AlignCenter,label);
                }
            }
            if (video && m && m->hasVideo && !ev.title) {
                const auto button = panCropButton(tr, current, y);
                if (!button.isEmpty()) {
                    p.setPen(QPen(QColor(220,230,245,135)));
                    p.setBrush(ev.id==panCropPressed ? Theme::accent() : QColor(27,30,37,225));
                    p.drawRoundedRect(button, 4, 4);
                    p.setPen(QPen(Theme::text(), 1.4, Qt::SolidLine, Qt::RoundCap));
                    const auto center = button.center();
                    p.drawPolyline(QPolygon({center+QPoint(-5,-6), center+QPoint(-5,2), center+QPoint(3,2)}));
                    p.drawPolyline(QPolygon({center+QPoint(-2,-3), center+QPoint(6,-3), center+QPoint(6,5)}));
                }
            }
            p.restore();
        }
        p.restore();
    }
    p.setClipRect(head,0,width()-head,height());
    if(d.hasLoop()) p.fillRect(x(d.loopStart),0,x(d.loopEnd)-x(d.loopStart),height(),QColor(75,150,255,48));
    double step=1.0/d.data.fps.value();
    while(step*scale<96) step*=2;
    if(step>=1) step=std::ceil(step);
    for(double s=std::floor(scroll/scale/step)*step;x(fromSeconds(s))<width();s+=step){
        int px=x(fromSeconds(s));
        p.setPen(Theme::textDim());
        p.drawText(px+5,28,formatTimecode(fromSeconds(s),d.data.fps));
        p.drawLine(px,18,px,ruler-1);
        p.setPen(QColor(255,255,255,20));
        p.drawLine(px,ruler,px,height());
    }
    p.save();
    p.setClipRect(head, 0, width() - head, height());
    p.setPen(Theme::marker());
    for(auto& m:d.data.markers){
        const int px = x(m.time);
        if (px < head || px >= width()) continue;
        p.drawLine(px,0,px,height());
        p.drawText(px+3,12,fontMetrics().elidedText(m.name, Qt::ElideRight, width() - px - 3));
    }
    p.restore();
    p.setPen(QPen(Theme::cursor(),scrubbing?2:1));
    p.drawLine(x(d.cursor),0,x(d.cursor),height());
    const int playhead=x(d.cursor);
    p.setBrush(Qt::white);
    p.drawPolygon(QPolygon({{playhead-6,0},{playhead+6,0},{playhead+6,9},
                            {playhead,16},{playhead-6,9}}));
    if(renderPosition){
        const int px=x(*renderPosition);
        const QColor renderColor("#ffb454");
        p.setPen(QPen(renderColor,2,Qt::DashLine));
        p.drawLine(px,ruler,px,height());
        p.fillRect(px-3,ruler-10,7,10,renderColor);
    }
    thumbs.endFrame();
    if(dropIndex>=0){
        p.setClipping(false);
        int line=std::clamp(ruler+(dropIndex-top)*row,ruler,height()-3);
        p.fillRect(0,line-1,width(),3,QColor("#67baff"));
        p.fillRect(0,line-4,9,9,QColor("#67baff"));
    }
    if (newTrackDrop) {
        const QString label = Ui::text("+ Soltar en pista nueva");
        const int badgeWidth = fontMetrics().horizontalAdvance(label) + 20;
        const QPoint pos(std::clamp(newTrackDrop->x() + 12, head, width() - badgeWidth),
                         std::clamp(newTrackDrop->y() - 29, ruler, height() - 24));
        const QRect badge(pos, QSize(badgeWidth, 24));
        p.fillRect(badge, QColor("#205380"));
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, label);
    }
}

std::optional<TimelineWidget::Handle> TimelineWidget::handleAt(QPoint point){
    auto tr=trackAt(point.y());
    if(!tr || point.x()<head) return {};
    int py=(point.y()-ruler)%row;
    if(py<2 || py>row-4) return {};
    for(auto it=tr->events.rbegin();it!=tr->events.rend();++it){
        int l=x(it->start), r=x(it->end());
        if(point.x()<l || point.x()>=r) continue;
        if(py<=15 && r-l>15){
            int a=it->fadeIn?x(it->start+it->fadeIn):l+5;
            int b=it->fadeOut?x(it->end()-it->fadeOut):r-6;
            if(std::abs(point.x()-a)<=6) return Handle{it->id,Edge::FadeIn,it->start+it->fadeIn};
            if(std::abs(point.x()-b)<=6) return Handle{it->id,Edge::FadeOut,it->end()-it->fadeOut};
        }
        int grip=std::min(6,(r-l)/3);
        if(point.x()-l<grip) return Handle{it->id,Edge::Start,it->start};
        if(r-point.x()<=grip) return Handle{it->id,Edge::End,it->end()};
        break;
    }
    return {};
}

Event* TimelineWidget::eventAt(QPoint point){
    auto track=trackAt(point.y());
    if(!track || point.x()<head) return nullptr;
    for(auto it=track->events.rbegin();it!=track->events.rend();++it)
        if(point.x()>=x(it->start) && point.x()<x(it->end())) return &*it;
    return nullptr;
}

QRect TimelineWidget::panCropButton(const Track& track, const Event& event, int trackY) const {
    const int left = std::max(head, x(event.start));
    int right = std::min(width(), x(event.end()));
    auto next = std::upper_bound(track.events.begin(), track.events.end(), event.start,
        [](Time at, const Event& candidate) { return at < candidate.start; });
    if (next != track.events.end() && next->id == event.id) ++next;
    if (next != track.events.end() && next->start < event.end()) right = std::min(right, x(next->start));
    if (right-left<62) return {};
    return QRect(right-30, trackY+row-30, 22, 21);
}

int TimelineWidget::panCropHit(QPoint point) {
    const auto* track = trackAt(point.y());
    if (!track || track->type != TrackType::Video) return 0;
    const auto* event = eventAt(point);
    if (!event || event->title) return 0;
    const auto* media = d.data.findMedia(event->mediaId);
    const int y = point.y() - (point.y()-ruler)%row;
    return media && media->hasVideo && panCropButton(*track, *event, y).contains(point) ? event->id : 0;
}

void TimelineWidget::openPanCrop(int id) {
    const auto* clip = d.findEvent(id);
    const auto* media = clip ? d.data.findMedia(clip->mediaId) : nullptr;
    if (media && media->hasVideo) editPanCrop(this, d, id, proxyPath ? proxyPath(media->path) : QString());
}

Event* TimelineWidget::gainAt(QPoint point){
    auto ev=eventAt(point);
    if(!ev || x(ev->end())-x(ev->start)<=16) return nullptr;
    return std::abs((point.y()-ruler)%row-gainY(ev->gain))<=3?ev:nullptr;
}

void TimelineWidget::editTrackVolume(int id) {
    const auto* track = d.data.findTrack(id);
    if (!track || track->type != TrackType::Audio) return;
    using D = Document;
    const double db = trackVolumeDb(track->level);
    const double initial = std::clamp(std::round(db * 10) / 10, D::minTrackVolumeDb, D::maxTrackVolumeDb);
    bool ok = false;
    const double value = QInputDialog::getDouble(this, Ui::text("Volumen de pista") + " · " + track->name,
        Ui::text("Volumen (dB)"), initial, D::minTrackVolumeDb, D::maxTrackVolumeDb, 1, &ok);
    if (ok && value != initial) d.setTrackVolumeDb(id, value);
}

void TimelineWidget::dragTrackVolume(int x) {
    constexpr double low = Document::minTrackVolumeDb;
    constexpr double high = Document::maxTrackVolumeDb;
    const int position = std::clamp(x - volumeGrabOffset, trackVolumeLeft, trackVolumeRight);
    const double fraction = double(position - trackVolumeLeft) / (trackVolumeRight - trackVolumeLeft);
    draggedVolumeDb = position == trackVolumePosition(0) ? 0.0 : std::round((low + fraction * (high - low)) * 2) / 2;
    update();
}

void TimelineWidget::mousePressEvent(QMouseEvent* e){
    if(gainDrag || volumeTrackId || panCropPressed) return;
    zoomTimer.stop();
    if(e->button()==Qt::MiddleButton){
        panning=true;
        origin=e->pos();
        initialScroll=scroll;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if(e->button()!=Qt::LeftButton) return;
    pause();
    origin=e->pos();
    if(e->x()>=head && e->y()<ruler){
        if(e->modifiers()&Qt::ShiftModifier){
            anchor=timeAt(e->x());
            selecting=true;
            d.setLoop(anchor,anchor);
            d.setCursor(anchor);
        }else{
            startScrub(e->x(),playheadHit(e->pos()));
        }
        return;
    }
    auto tr=trackAt(e->y());
    if(tr) d.selectedTrackId=tr->id;
    if(e->x()<head){
        headerId=tr?tr->id:0;
        if (tr && tr->type == TrackType::Audio &&
            trackVolumeBox.contains(e->x(), (e->y() - ruler) % row)) {
            headerId = 0;
            volumeTrackId = tr->id;
            const int offset = e->x() - trackVolumePosition(trackVolumeDb(tr->level));
            volumeGrabOffset = std::abs(offset) <= 5 ? offset : 0;
            if (std::abs(offset) > 5) dragTrackVolume(e->x());
            setCursor(Qt::SizeHorCursor);
            return;
        }
        if(tr && (e->y()-ruler)%row>=37 && (e->y()-ruler)%row<62){
            int px=e->x()-12;
            if(px>=0 && px<65 && px%35<30){
                headerId=0;
                d.checkpoint("Mute / Solo");
                bool& flag=px<35?tr->mute:tr->solo;
                flag=!flag;
                d.commit();
            }
        }
        update();
        return;
    }
    if(!(e->modifiers()&Qt::ControlModifier)){
        if (const int id = panCropHit(e->pos())) {
            panCropPressed = id;
            update();
            return;
        }
        auto handle=handleAt(e->pos());
        if(handle){
            d.selectWithGroup(handle->id,false);
            drag=handle;
            target=handle->at;
            return;
        }
        if(auto ev=gainAt(e->pos())){
            gainDrag=ev->id;
            initialGain=ev->gain;
            edits={*ev};
            setCursor(Qt::SizeVerCursor);
            update();
            return;
        }
    }
    if(e->modifiers()==Qt::NoModifier && playheadHit(e->pos())){
        startScrub(e->x(),true);
        return;
    }
    anchor=timeAt(e->x());
    if(tr) for(auto it=tr->events.rbegin();it!=tr->events.rend();++it){
        if(e->x()<x(it->start)||e->x()>=x(it->end())) continue;
        bool ctrl=e->modifiers()&Qt::ControlModifier;
        if(!it->selected||ctrl||d.ignoreGrouping) d.selectWithGroup(it->id,ctrl);
        else d.data.activeEventId=it->id;
        moving=it->selected;
        fromTrack=toTrack=tr->id;
        d.setCursor(anchor);
        return;
    }
    d.deselectAll();
    selecting=true;
    d.setLoop(anchor,anchor);
    d.setCursor(anchor);
    update();
}

void TimelineWidget::mouseMoveEvent(QMouseEvent* e){
    if (panCropPressed) return;
    if (volumeTrackId) {
        if (e->buttons().testFlag(Qt::LeftButton) && (draggedVolumeDb || e->x() != origin.x()))
            dragTrackVolume(e->x());
        return;
    }
    if(scrubbing){
        scrubPointer=e->x();
        if(scrubPointer<head || scrubPointer>=width()){
            if(!scrubScroll.isActive()) scrubScroll.start();
        }else scrubScroll.stop();
        scrubTo(scrubPointer);
        return;
    }
    if(headerId && e->buttons().testFlag(Qt::LeftButton)){
        if(dropIndex>=0 || (e->pos()-origin).manhattanLength()>=QApplication::startDragDistance()){
            setCursor(Qt::ClosedHandCursor);
            positionTrack(e->y());
        }
        return;
    }
    if(panning){
        scroll=std::max(0,initialScroll+origin.x()-e->x());
        update();
        return;
    }
    if(gainDrag){
        auto& ev=edits.front();
        ev.gain=std::clamp(initialGain+(origin.y()-e->y())/double(gainRange),0.,1.);
        auto tr=trackAt(origin.y());
        QToolTip::showText(e->globalPos(),gainLabel(tr && tr->type==TrackType::Video,ev.gain),this);
        update();
        return;
    }
    if(drag){
        target=d.snap(drag->at+fromSeconds((e->x()-origin.x())/scale));
        if(d.snapping && !(e->modifiers()&Qt::ShiftModifier) &&
           (drag->edge==Edge::Start || drag->edge==Edge::End)){
            Time nearest=target;
            int distance=7;
            auto consider=[&](Time point){
                int gap=std::abs(x(point)-x(target));
                if(point!=drag->at && gap<distance){nearest=point;distance=gap;}
            };
            consider(d.cursor);
            for(auto& marker:d.data.markers) consider(marker.time);
            for(auto& track:d.data.tracks) for(auto& ev:track.events)
                if(!ev.selected){consider(ev.start);consider(ev.end());}
            target=nearest;
        }
        edits=d.edgePreview(drag->id,drag->edge,target);
        update();
        return;
    }
    if(!e->buttons()){
        if(e->x()>=head && e->y()<ruler){
            setCursor(Qt::SizeHorCursor);
            setToolTip(Ui::text("Arrastra el cursor · Mayús + arrastrar para seleccionar un intervalo"));
            return;
        }
        if(auto track=trackAt(e->y()); e->x()<head && track){
            int y=(e->y()-ruler)%row;
            if (track->type == TrackType::Audio && trackVolumeBox.contains(e->x(), y)) {
                setCursor(Qt::SizeHorCursor);
                setToolTip(Ui::text("Arrastra para ajustar el volumen de pista"));
                return;
            }
            bool button=y>=37 && y<62 && e->x()>=12 && e->x()<77;
            setCursor(button?Qt::PointingHandCursor:Qt::OpenHandCursor);
            setToolTip(button?(e->x()<45?Ui::text("Silenciar"):"Solo"):Ui::text("Arrastra para cambiar el orden · Clic derecho para ver opciones"));
            return;
        }
        if (panCropHit(e->pos())) {
            setCursor(Qt::PointingHandCursor);
            setToolTip("Pan/Crop…");
            return;
        }
        auto handle=handleAt(e->pos());
        if(!handle){
            if(auto ev=gainAt(e->pos())){
                setCursor(Qt::SizeVerCursor);
                setToolTip(gainLabel(trackAt(e->y())->type==TrackType::Video,ev->gain)+Ui::text(" · Arrastra arriba o abajo"));
            }else if(playheadHit(e->pos())){
                setCursor(Qt::SizeHorCursor);
                setToolTip(Ui::text("Arrastra para mover el cursor"));
            }else{ unsetCursor(); setToolTip({}); }
            return;
        }
        bool fade=handle->edge==Edge::FadeIn || handle->edge==Edge::FadeOut;
        setCursor(fade?Qt::PointingHandCursor:Qt::SizeHorCursor);
        setToolTip(fade?Ui::text("Arrastra para ajustar el fundido"):Ui::text("Arrastra para recortar o recuperar material"));
        return;
    }
    if(selecting) d.setLoop(anchor,timeAt(e->x()));
    if(!moving) return;
    auto src=d.data.findTrack(fromTrack), dest=trackAt(e->y());
    toTrack=(src && dest && src->type==dest->type)?dest->id:fromTrack;
    setCursor(dest && src && src->type!=dest->type?Qt::ForbiddenCursor:Qt::SizeAllCursor);
    delta=d.snap(fromSeconds((e->x()-origin.x())/scale));
    Time earliest=INT64_MAX;
    for(auto& tr:d.data.tracks) for(auto& ev:tr.events)
        if(ev.selected) earliest=std::min(earliest,ev.start);
    if(earliest==INT64_MAX) return;
    if(d.snapping){
        Time target=earliest+delta;
        for(auto& tr:d.data.tracks) for(auto& ev:tr.events)
            if(!ev.selected && std::abs(x(ev.end())-x(target))<=6) delta=ev.end()-earliest;
    }
    delta=std::max(-earliest,delta);
    update();
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent* e){
    unsetCursor();
    if (panCropPressed && e->button()==Qt::LeftButton) {
        const int id = panCropPressed;
        panCropPressed = 0;
        update();
        if (panCropHit(e->pos()) == id) openPanCrop(id);
        return;
    }
    if (volumeTrackId) {
        if (e->button() != Qt::LeftButton) return;
        if (draggedVolumeDb || e->x() != origin.x()) dragTrackVolume(e->x());
        const int id = volumeTrackId;
        volumeTrackId = 0;
        if (draggedVolumeDb) d.setTrackVolumeDb(id, *draggedVolumeDb);
        draggedVolumeDb.reset();
        update();
        return;
    }
    if(scrubbing && e->button()==Qt::LeftButton){
        scrubScroll.stop();
        scrubTo(e->x());
        scrubbing=false;
        return;
    }
    if(gainDrag){
        if(e->button()!=Qt::LeftButton) return;
        int id=gainDrag;
        gainDrag=0;
        double gain=edits.front().gain;
        edits.clear();
        QToolTip::hideText();
        d.setEventGain(id,gain);
        update();
        return;
    }
    if(e->button()==Qt::MiddleButton){panning=false;return;}
    if(e->button()==Qt::LeftButton && headerId){
        trackScroll.stop();
        int id=headerId, slot=dropIndex;
        headerId=0;
        dropIndex=-1;
        if(slot>=0){
            auto track=d.data.findTrack(id);
            if(track){
                int index=int(track-d.data.tracks.data());
                d.moveTrack(id,slot-(index<slot));
                showTrack(id);
            }
        }
        update();
        return;
    }
    if(drag){
        auto handle=*drag;
        drag.reset();
        edits.clear();
        d.editEdge(handle.id,handle.edge,target);
    }
    if(moving){
        auto src=d.data.findTrack(fromTrack), dest=trackAt(e->y());
        if(src && dest && src->type==dest->type){
            d.moveSelectedBy(delta,fromTrack,dest->id);
            showTrack(dest->id);
        }
    }
    moving=selecting=false;
    delta=0;
    update();
}

void TimelineWidget::positionTrack(int y){
    dragY=y;
    auto track=d.data.findTrack(headerId);
    if(!track){trackScroll.stop();headerId=0;dropIndex=-1;update();return;}
    int index=int(track-d.data.tracks.data());
    int target=std::min(top+std::max(0,y-ruler)/row,int(d.data.tracks.size())-1);
    dropIndex=target+(target>index);
    if(y<ruler+16 || y>height()-16){
        if(!trackScroll.isActive()) trackScroll.start();
    }else trackScroll.stop();
    update();
}

void TimelineWidget::addTitle(Time at,int track){
    pause();
    TitleStyle style;
    style.text=Ui::text("Título");
    if(!editTitle(this,d.data,at,0,style)) return;
    d.addTitle(at,track,style);
    showTrack(d.selectedTrackId);
}

void TimelineWidget::contextMenuEvent(QContextMenuEvent* e){
    if(headerId || moving || drag || gainDrag || volumeTrackId || panCropPressed || scrubbing) return;
    pause();
    auto track=trackAt(e->y());
    int index=track?int(track-d.data.tracks.data()):-1;
    if(track) d.selectedTrackId=track->id;
    update();
    QMenu menu(this);
    if(!track || track->type==TrackType::Video){
        const auto timestamp=e->x()<head?d.cursor:timeAt(e->x());
        auto title=menu.addAction(Ui::text("Añadir texto…"));
        connect(title,&QAction::triggered,this,[this,timestamp,id=track?track->id:0]{addTitle(timestamp,id);});
    }
    if(auto ev=eventAt(e->pos())){
        int id=ev->id;
        bool video=track->type==TrackType::Video;
        if(ev->title){
            auto edit=menu.addAction(Ui::text("Editar texto…"));
            connect(edit,&QAction::triggered,this,[this,id]{
                const auto clip=d.findEvent(id);
                if(!clip || !clip->title) return;
                auto style=*clip->title;
                auto at=std::clamp(d.cursor,clip->start,std::max(clip->start,clip->end()-d.frameTime()));
                if(editTitle(this,d.data,at,id,style)) d.setTitle(id,style);
            });
        }else if(video){
            if (const auto* media = d.data.findMedia(ev->mediaId); media && media->hasVideo) {
                auto correction = menu.addAction(Ui::text("Corrección de color") + "…");
                connect(correction, &QAction::triggered, this, [this, id, at=timeAt(e->x()), path=media->path] {
                    editClipColor(this, d, id, proxyPath ? proxyPath(path) : QString(), at);
                });
                auto copy = menu.addAction(Ui::text("Copiar corrección de color"));
                connect(copy, &QAction::triggered, this, [this, id] { d.copyClipColor(id); });
                auto paste = menu.addAction(Ui::text("Pegar corrección de color"));
                paste->setEnabled(d.hasCopiedClipColor());
                connect(paste, &QAction::triggered, this, [this, id] { d.pasteClipColor(id); });
            }
            auto pan=menu.addAction("Pan/Crop…");
            connect(pan,&QAction::triggered,this,[this,id]{openPanCrop(id);});
        }
        QString label=video?Ui::text("Opacidad del clip"):Ui::text("Volumen del clip");
        auto adjust=menu.addAction(label+"…");
        connect(adjust,&QAction::triggered,this,[this,id,label]{
            auto clip=d.findEvent(id);
            if(!clip) return;
            bool ok=false;
            double value=QInputDialog::getDouble(this,label,Ui::text("Porcentaje (0–100)"),clip->gain*100,0,100,1,&ok);
            if(ok) d.setEventGain(id,value/100.);
        });
        auto reset=menu.addAction(video?Ui::text("Restablecer opacidad"):Ui::text("Restablecer volumen"));
        reset->setEnabled(ev->gain!=1.);
        connect(reset,&QAction::triggered,this,[this,id]{d.setEventGain(id,1.);});
        if (ev->groupId && std::any_of(d.data.tracks.begin(), d.data.tracks.end(), [&](const Track& other) {
            return other.type != track->type &&
                std::any_of(other.events.begin(), other.events.end(), [&](const Event& clip) {
                    return clip.groupId == ev->groupId;
                });
        })) {
            auto* match = menu.addAction(Ui::text("Igualar color de pistas enlazadas"));
            connect(match, &QAction::triggered, this, [this, id] {
                Track* source = nullptr;
                if (const auto* clip = d.findEvent(id, &source))
                    d.setTrackColor(source->id, source->color, clip->groupId);
            });
        }
        menu.addSeparator();
    }
    auto add=[&](QString label,TrackType type){
        auto a=menu.addAction(label);
        connect(a,&QAction::triggered,this,[this,type]{
            d.addTrack(type);
            showTrack(d.selectedTrackId);
        });
    };
    add(Ui::text("Añadir pista de vídeo"),TrackType::Video);
    add(Ui::text("Añadir pista de audio"),TrackType::Audio);
    if(track){
        menu.addSeparator();
        int id=track->id;
        auto* color = menu.addAction(Ui::text("Color de pista") + "…");
        connect(color, &QAction::triggered, this, [this, id] {
            const auto* selected = d.data.findTrack(id);
            if (!selected) return;
            d.setTrackColor(id, QColorDialog::getColor(selected->color, this, Ui::text("Color de pista")));
        });
        if (track->type == TrackType::Audio) {
            auto volume = menu.addAction(Ui::text("Volumen de pista") + "…");
            connect(volume, &QAction::triggered, this, [this, id] { editTrackVolume(id); });
            auto resetVolume = menu.addAction(Ui::text("Restablecer volumen de pista"));
            resetVolume->setEnabled(track->level != 1.0);
            connect(resetVolume, &QAction::triggered, this, [this, id] { d.setTrackVolumeDb(id, 0); });
        }
        auto rename=menu.addAction(Ui::text("Renombrar pista…"));
        connect(rename,&QAction::triggered,this,[this,id]{
            auto t=d.data.findTrack(id);
            if(!t) return;
            auto name=QInputDialog::getText(this,Ui::text("Renombrar pista"),Ui::text("Nombre"),QLineEdit::Normal,t->name).trimmed();
            if(!name.isEmpty() && name!=t->name){
                d.checkpoint(Ui::text("Renombrar pista"));
                t->name=name;
                d.commit();
            }
        });
        auto move=[&](QString label,int destination){
            auto a=menu.addAction(label);
            a->setEnabled(destination>=0 && destination<int(d.data.tracks.size()));
            connect(a,&QAction::triggered,this,[this,id,destination]{d.moveTrack(id,destination);showTrack(id);});
        };
        move(Ui::text("Subir pista"),index-1);
        move(Ui::text("Bajar pista"),index+1);
        menu.addSeparator();
        for(bool solo:{false,true}){
            auto a=menu.addAction(solo?"Solo":Ui::text("Silenciar"));
            a->setCheckable(true);
            a->setChecked(solo?track->solo:track->mute);
            connect(a,&QAction::triggered,this,[this,id,solo](bool checked){
                if(auto t=d.data.findTrack(id)){
                    d.checkpoint("Mute / Solo");
                    (solo?t->solo:t->mute)=checked;
                    d.commit();
                }
            });
        }
        menu.addSeparator();
        auto remove=menu.addAction(Ui::text("Eliminar pista"));
        connect(remove,&QAction::triggered,this,[this]{d.deleteSelectedTrack();showTrack(d.selectedTrackId);});
    }
    menu.exec(e->globalPos());
    setFocus();
}

void TimelineWidget::zoom(double factor,int at){
    if(at<0) at=std::clamp(x(d.cursor),head,width());
    double s=(scroll+at-head)/scale;
    scale=std::clamp(scale*factor,0.5,12000.);
    scroll=std::max(0,int(s*scale)-at+head);
    update();
}
void TimelineWidget::showTrack(int id){
    int rows=std::max(1,(height()-ruler)/row);
    for(int i=0;i<int(d.data.tracks.size());++i)
        if(d.data.tracks[i].id==id) top=std::clamp(top,std::max(0,i-rows+1),i);
    update();
}
void TimelineWidget::setRenderPosition(std::optional<Time> position){
    if(position){
        if(!renderPosition){
            zoomTimer.stop();
            scrollBeforeRender=scroll;
        }
        const int px=x(*position);
        if(width()>head && (px<head || px>=width()-16))
            scroll=std::max(0,scroll+px-head-(width()-head)/4);
    }else if(renderPosition){
        scroll=scrollBeforeRender;
    }
    renderPosition=position;
    update();
}

void TimelineWidget::resetView(){
    zoomTimer.stop();
    panCropPressed = 0;
    volumeTrackId = 0;
    draggedVolumeDb.reset();
    scroll=0;
    top=0;
    follow();
}

void TimelineWidget::follow(){
    int px=x(d.cursor);
    if(!scrubbing && (px<head||px>=width())) scroll=std::max(0,scroll+px-head-(width()-head)/4);
    update();
}
void TimelineWidget::wheelEvent(QWheelEvent* e){
    if (volumeTrackId) return;
    int dy=e->angleDelta().y(), dx=e->angleDelta().x();
    if(dx || (e->modifiers()&Qt::ShiftModifier)){
        int pixels=e->pixelDelta().x();
        if(!pixels) pixels=e->pixelDelta().y();
        scroll=std::max(0,scroll-(pixels?pixels:(dx?dx:dy)));
    } else if((e->modifiers()&Qt::ControlModifier) || e->position().x()<head){
        wheelRemainder+=dy;
        top=std::clamp(top-wheelRemainder/120,0,std::max(0,int(d.data.tracks.size())-1));
        wheelRemainder%=120;
    } else if(!moving && !drag && !selecting && !scrubbing && !panning){
        if(!zoomTimer.isActive()) zoomTarget=scale;
        zoomAnchor=int(e->position().x());
        zoomTarget=std::clamp(zoomTarget*std::pow(1.22,dy/120.),0.5,12000.);
        if(!zoomTimer.isActive()) zoomTimer.start();
    }
    update();
}
void TimelineWidget::dragEnterEvent(QDragEnterEvent* e){
    if(e->mimeData()->hasUrls()||e->mimeData()->hasFormat(MediaPoolWidget::mimeType()))
        dragMoveEvent(e);
}
bool TimelineWidget::dropOnNewTrack(const QDropEvent& event) {
    return event.keyboardModifiers().testFlag(Qt::ShiftModifier) ||
        (event.pos().y() >= ruler && !trackAt(event.pos().y()));
}
void TimelineWidget::dragMoveEvent(QDragMoveEvent* e) {
    newTrackDrop = dropOnNewTrack(*e) ? std::optional<QPoint>(e->pos()) : std::nullopt;
    e->setDropAction(Qt::CopyAction);
    e->accept();
    update();
}
void TimelineWidget::dragLeaveEvent(QDragLeaveEvent* e) {
    newTrackDrop.reset();
    e->accept();
    update();
}
void TimelineWidget::dropEvent(QDropEvent* e){
    newTrackDrop.reset();
    const bool newTracks = dropOnNewTrack(*e);
    pause();
    Time at=timeAt(e->pos().x());
    auto tr=trackAt(e->pos().y());
    int id=tr?tr->id:0;
    QStringList paths;
    for(auto url:e->mimeData()->urls()) if(url.isLocalFile()) paths<<url.toLocalFile();
    if(!paths.empty()) importFiles(paths,at,id,newTracks);
    QList<int> media;
    for (const auto& part : e->mimeData()->data(MediaPoolWidget::mimeType()).split(','))
        if (const int mediaId = part.toInt()) media.push_back(mediaId);
    d.addMediaToTimeline(media, at, id, newTracks);
    if (newTracks) showTrack(d.selectedTrackId);
    update();
    e->setDropAction(Qt::CopyAction);
    e->accept();
}
