#include "PanCrop.h"
#include "ui/Language.h"
#include "engine/Compositor.h"
#include <QtWidgets>
#include <algorithm>

namespace {
class Canvas : public QWidget {
    QPoint last;
    bool rotating = false;
public:
    QImage frame;
    QRect fit;
    Framing framing;
    std::function<void(QPoint)> shift;
    std::function<void(double)> rotate;
    std::function<void(double)> zoom;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),Qt::black);
        if(frame.isNull()){
            p.setPen(Qt::white);
            p.drawText(rect(),Qt::AlignCenter,Ui::text("Fotograma no disponible"));
        } else drawFramed(p,frame,size(),fit,framing);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        last = e->pos();
        rotating = e->modifiers().testFlag(Qt::ControlModifier);
        setCursor(rotating ? Qt::SizeHorCursor : Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!e->buttons().testFlag(Qt::LeftButton)) return;
        const auto delta = e->pos() - last;
        if (rotating) {
            if (delta.x()) rotate(delta.x());
        } else if (!delta.isNull()) shift(delta);
        last = e->pos();
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton) setCursor(Qt::OpenHandCursor);
    }
    void wheelEvent(QWheelEvent* e) override { zoom(e->angleDelta().y()/24.); }
};
}

void editPanCrop(QWidget* parent,Document& doc,int id,QString proxy){
    auto original=doc.findEvent(id);
    if(!original) return;
    Event clip=*original;
    auto source=doc.data.findMedia(clip.mediaId);
    if(!source || clip.length<=0) return;
    MediaInfo media=*source;
    auto fps=doc.data.fps;
    const int last=int(std::max<Time>(0,timeToFrame(clip.length-1,fps)));
    QDialog dialog(parent);
    dialog.setWindowTitle("Pan/Crop  ·  "+media.fileName());
    auto layout=new QVBoxLayout(&dialog);
    auto body=new QHBoxLayout;
    layout->addLayout(body);
    auto view=new Canvas;
    view->setObjectName("panCanvas");
    view->setFixedSize(QSize(doc.data.width,doc.data.height).scaled(640,360,Qt::KeepAspectRatio));
    const auto decode=fitRect(media.width,media.height,960,540);
    view->setCursor(Qt::OpenHandCursor);
    body->addWidget(view);
    auto form=new QFormLayout;
    body->addLayout(form);
    using F=Framing;
    const QStringList names={"Zoom",Ui::text("Posición X"),Ui::text("Posición Y"),Ui::text("Izquierda"),Ui::text("Derecha"),
                             Ui::text("Arriba"),Ui::text("Abajo"),Ui::text("Rotación")};
    QDoubleSpinBox* fields[F::Count];
    for(int i:{F::Zoom,F::X,F::Y,F::Rotation,F::Left,F::Right,F::Top,F::Bottom}){
        if(i==F::Left) form->addRow(new QLabel(Ui::text("Recortar bordes")));
        auto field=fields[i]=new QDoubleSpinBox;
        field->setObjectName("panField"+QString::number(i));
        field->setRange(F::minimum(i),F::maximum(i));
        field->setSuffix(i==F::Rotation ? "°" : " %");
        if(i==F::Rotation) field->setSingleStep(5);
        field->setDecimals(2);
        field->setKeyboardTracking(false);
        form->addRow(names[i],field);
    }
    auto clear=new QPushButton(Ui::text("Restablecer todo"));
    form->addRow(clear);
    layout->addWidget(new QLabel(Ui::text("Arrastra para mover · Ctrl + arrastra a los lados para girar · Rueda para ampliar")));
    auto row=new QHBoxLayout;
    layout->addLayout(row);
    auto timecode=new QLabel;
    auto slider=new QSlider(Qt::Horizontal);
    slider->setObjectName("panTime");
    slider->setRange(0,last);
    slider->setValue(int(std::clamp<Time>(timeToFrame(doc.cursor-clip.start,fps),0,last)));
    row->addWidget(timecode);
    row->addWidget(slider,1);
    auto actions=new QHBoxLayout;
    layout->addLayout(actions);
    auto keys=new QComboBox;
    actions->addWidget(keys,1);
    auto add=new QPushButton(Ui::text("Añadir clave"));
    auto remove=new QPushButton(Ui::text("Eliminar clave"));
    actions->addWidget(add);
    actions->addWidget(remove);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(Ui::text("Aplicar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(Ui::text("Cancelar"));
    actions->addWidget(buttons);
    for(auto button:dialog.findChildren<QPushButton*>()) button->setAutoDefault(false);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);

    VideoDecoder decoder;
    if(media.isImage) view->frame=QImage(media.path);
    else if(proxy.isEmpty() || !decoder.open(proxy,true)) decoder.open(media.path,true);
    auto position=[&]{ return frameToTime(slider->value(),fps); };
    auto at=[&]{ return snapToFrame(clip.offset+position(),fps); };
    auto refresh=[&]{
        auto t=at();
        view->framing=clip.framingAt(t);
        view->fit=fitRect(media.width,media.height,view->width(),view->height(),doc.data.fillFrame,
                          view->framing.values[F::Rotation]);
        view->update();
        for(int i=0;i<F::Count;++i){
            QSignalBlocker block(fields[i]);
            fields[i]->setValue(view->framing.values[i]);
        }
        timecode->setText(formatTimecode(position(),fps));
        keys->clear();
        keys->addItem(Ui::text("Fotogramas clave"));
        for(const auto& key:clip.pan){
            auto local=snapToFrame(key.first-clip.offset,fps);
            if(local<0 || local>=clip.length) continue;
            keys->addItem(formatTimecode(local,fps),int(timeToFrame(local,fps)));
            if(key.first==t) keys->setCurrentIndex(keys->count()-1);
        }
        bool here=clip.pan.count(t);
        add->setEnabled(!here);
        remove->setEnabled(here);
        clear->setEnabled(!clip.pan.empty());
    };
    auto change=[&](int i,double value){
        auto f=view->framing;
        f.values[i]=std::clamp(value,F::minimum(i),F::maximum(i));
        clip.pan[at()]=f;
        refresh();
    };
    view->shift=[&](QPoint delta){
        auto f=view->framing;
        f.values[F::X]=std::clamp(f.values[F::X]+100.*delta.x()/view->width(),-400.,400.);
        f.values[F::Y]=std::clamp(f.values[F::Y]+100.*delta.y()/view->height(),-400.,400.);
        clip.pan[at()]=f;
        refresh();
    };
    view->zoom=[&](double delta){ change(F::Zoom,view->framing.values[F::Zoom]+delta); };
    view->rotate=[&](double delta){ change(F::Rotation,view->framing.values[F::Rotation]+delta); };
    for(int i=0;i<F::Count;++i)
        QObject::connect(fields[i],qOverload<double>(&QDoubleSpinBox::valueChanged),&dialog,[&,i](double v){change(i,v);});
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{clip.pan[at()]=view->framing;refresh();});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{clip.pan.erase(at());refresh();});
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{clip.pan.clear();refresh();});
    QObject::connect(keys,qOverload<int>(&QComboBox::activated),&dialog,[&](int i){
        if(i>0) slider->setValue(keys->itemData(i).toInt());
    });
    QTimer seek;
    seek.setSingleShot(true);
    auto load=[&]{
        if(decoder.isOpen()) view->frame=decoder.frameAt(at(),decode.width(),decode.height());
        view->update();
    };
    QObject::connect(&seek,&QTimer::timeout,&dialog,load);
    QObject::connect(slider,&QSlider::valueChanged,&dialog,[&]{refresh();seek.start(35);});
    refresh();
    load();
    if(dialog.exec()!=QDialog::Accepted) return;
    auto event=doc.findEvent(id);
    if(!event || event->pan==clip.pan) return;
    doc.checkpoint("Pan/Crop");
    event->pan=std::move(clip.pan);
    doc.commit();
}
