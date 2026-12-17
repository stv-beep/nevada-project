#include "TimelineWidget.h"
#include "MediaPoolWidget.h"
#include "Theme.h"
#include <QtWidgets>

TimelineWidget::TimelineWidget(Document& doc):d(doc) {
    setAcceptDrops(true);
    setMouseTracking(true);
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
    int y=ruler;
    for(int i=top;i<int(d.data.tracks.size()) && y<height();++i,y+=row){
        auto& tr=d.data.tracks[i];
        bool video=tr.type==TrackType::Video;
        QColor color=video?Theme::videoEvent():Theme::audioEvent();
        p.fillRect(0,y,head-1,row-2,tr.id==d.selectedTrackId?Theme::trackHeaderSel():Theme::trackHeader());
        p.fillRect(0,y,4,row-2,color.lighter(160));
        p.setPen(Qt::white);
        p.drawText(13,y+23,tr.name);
        for(int k=0;k<2;++k){
            QRect box(12+35*k,y+37,30,25);
            p.fillRect(box,(k?tr.solo:tr.mute)?Theme::accent():Theme::panel());
            p.drawText(box,Qt::AlignCenter,k?"S":"M");
        }
        p.fillRect(head,y,width()-head,row-2,video?Theme::trackVideo():Theme::trackAudio());
        p.save();
        p.setClipRect(head,y,width()-head,row);
        std::optional<Event> previous;
        for(const auto& original:tr.events){
            auto match=std::find_if(edits.begin(),edits.end(),[&](const Event& ev){return ev.id==original.id;});
            const Event& ev=match==edits.end()?original:*match;
            Time t=ev.start+(ev.selected?delta:0);
            Event current=ev;
            current.start=t;
            Time overlap=d.data.autoCrossfade && previous?overlapDuration(*previous,current):0;
            previous=current;
            QRect box(x(t),y+3,std::max(2,x(t+ev.length)-x(t)),row-8);
            if(box.right()<head || box.left()>=width()) continue;
            p.fillRect(box,color);
            p.fillRect(box.x(),box.y(),box.width(),21,color.darker(135));
            p.setPen(QPen(ev.selected?Theme::eventSelected():color.lighter(145),ev.selected?2:1));
            p.drawRect(box.adjusted(1,1,-1,-1));
            auto m=d.data.findMedia(ev.mediaId);
            p.save();
            p.setClipRect(box.adjusted(1,1,-1,-1),Qt::IntersectClip);
            p.setPen(Qt::white);
            p.drawText(box.adjusted(10,3,-8,-1),Qt::AlignLeft|Qt::AlignTop,m?m->fileName():"?");
            if(video) p.drawText(box.adjusted(6,28,-4,0),Qt::AlignLeft,formatTimecode(ev.length,d.data.fps));
            else if(m) waves.paint(p,m->path,ev,box.adjusted(0,22,0,-2),scale);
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
    p.setPen(Theme::marker());
    for(auto& m:d.data.markers){
        p.drawLine(x(m.time),0,x(m.time),height());
        p.drawText(x(m.time)+3,12,m.name);
    }
    p.setPen(Theme::cursor());
    p.drawLine(x(d.cursor),0,x(d.cursor),height());
    p.fillRect(x(d.cursor)-4,0,9,6,Qt::white);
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

void TimelineWidget::mousePressEvent(QMouseEvent* e){
    if(e->button()!=Qt::LeftButton) return;
    pause();
    origin=e->pos();
    auto tr=trackAt(e->y());
    if(tr) d.selectedTrackId=tr->id;
    if(e->x()<head){
        if(tr && (e->y()-ruler)%row>=37 && (e->y()-ruler)%row<62){
            int px=e->x()-12;
            if(px>=0 && px<65 && px%35<30){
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
        auto handle=handleAt(e->pos());
        if(handle){
            d.selectWithGroup(handle->id,false);
            drag=handle;
            target=handle->at;
            return;
        }
    }
    anchor=timeAt(e->x());
    if(tr) for(auto it=tr->events.rbegin();it!=tr->events.rend();++it){
        if(e->x()<x(it->start)||e->x()>=x(it->end())) continue;
        bool ctrl=e->modifiers()&Qt::ControlModifier;
        if(!it->selected||ctrl) d.selectWithGroup(it->id,ctrl);
        moving=it->selected;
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
        auto handle=handleAt(e->pos());
        if(!handle){ unsetCursor(); setToolTip({}); return; }
        bool fade=handle->edge==Edge::FadeIn || handle->edge==Edge::FadeOut;
        setCursor(fade?Qt::PointingHandCursor:Qt::SizeHorCursor);
        setToolTip(fade?"Arrastra para ajustar el fundido":"Arrastra para recortar o recuperar material");
        return;
    }
    if(selecting) d.setLoop(anchor,timeAt(e->x()));
    if(!moving) return;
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

void TimelineWidget::mouseReleaseEvent(QMouseEvent*){
    if(drag){
        auto handle=*drag;
        drag.reset();
        edits.clear();
        d.editEdge(handle.id,handle.edge,target);
    }
    if(moving && delta) d.moveSelectedBy(delta);
    moving=selecting=false;
    delta=0;
    update();
}

void TimelineWidget::zoom(double factor,int at){
    if(at<0) at=std::clamp(x(d.cursor),head,width());
    double s=(scroll+at-head)/scale;
    scale=std::clamp(scale*factor,0.5,12000.);
    scroll=std::max(0,int(s*scale)-at+head);
    update();
}
void TimelineWidget::follow(){
    int px=x(d.cursor);
    if(px<head||px>=width()) scroll=std::max(0,scroll+px-head-(width()-head)/4);
    update();
}
void TimelineWidget::wheelEvent(QWheelEvent* e){
    int dir=e->angleDelta().y()>0?1:-1;
    if(e->modifiers()&Qt::ShiftModifier) scroll=std::max(0,scroll-dir*110);
    else if(e->modifiers()&Qt::ControlModifier)
        top=std::clamp(top-dir,0,std::max(0,int(d.data.tracks.size())-1));
    else zoom(dir>0?1.35:1/1.35,e->position().x());
    update();
}
void TimelineWidget::dragEnterEvent(QDragEnterEvent* e){
    if(e->mimeData()->hasUrls()||e->mimeData()->hasFormat(MediaPoolWidget::mimeType()))
        e->acceptProposedAction();
}
void TimelineWidget::dropEvent(QDropEvent* e){
    pause();
    Time at=timeAt(e->pos().x());
    auto tr=trackAt(e->pos().y());
    int id=tr?tr->id:0;
    QStringList paths;
    for(auto url:e->mimeData()->urls()) if(url.isLocalFile()) paths<<url.toLocalFile();
    if(!paths.empty()) importFiles(paths,at,id);
    for(auto part:e->mimeData()->data(MediaPoolWidget::mimeType()).split(',')){
        auto m=d.data.findMedia(part.toInt());
        if(!m) continue;
        d.addMediaToTimeline(m->id,at,id);
        at+=m->isImage?5*kSecond:d.snap(m->duration);
    }
    e->setDropAction(Qt::CopyAction);
    e->accept();
}
