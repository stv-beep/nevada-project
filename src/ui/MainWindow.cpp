#include "MainWindow.h"
#include "MediaPoolWidget.h"
#include "PreviewWidget.h"
#include "TimelineWidget.h"
#include "media/MediaProbe.h"
#include "engine/Renderer.h"
#include <QtWidgets>
#include <windows.h>

MainWindow::MainWindow(){
    resize(1260,790);
    pool=new MediaPoolWidget;
    preview=new PreviewWidget;
    timeline=new TimelineWidget(d);
    timeline->setObjectName("timeline");
    auto panels=new QSplitter;
    auto panel=[&](QString title,QWidget* widget){
        auto box=new QWidget;
        auto layout=new QVBoxLayout(box);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(1);
        auto label=new QLabel(title);
        label->setStyleSheet("background:#383838; padding:6px 10px; font-weight:600");
        layout->addWidget(label);
        layout->addWidget(widget,1);
        panels->addWidget(box);
        return layout;
    };
    auto media=panel("Medios del proyecto",pool);
    auto hint=new QLabel("Arrastra archivos aquí   ·   Doble clic para insertar en el cursor");
    hint->setStyleSheet("padding:8px; color:#bdbdbd");
    media->addWidget(hint);
    auto monitor=panel("Vista previa",preview);
    auto transport=new QToolBar;
    monitor->addWidget(transport);
    auto split=new QSplitter(Qt::Vertical);
    split->addWidget(panels);
    split->addWidget(timeline);
    panels->setSizes({530,730});
    split->setSizes({425,280});
    setCentralWidget(split);
    auto toolbar=addToolBar("Edición");
    toolbar->setMovable(false);
    auto file=menuBar()->addMenu("&Archivo");
    auto edit=menuBar()->addMenu("&Edición");
    auto insert=menuBar()->addMenu("&Insertar");
    auto nav=menuBar()->addMenu("&Reproducción");
    auto options=menuBar()->addMenu("&Opciones");
    auto action=[this](QMenu* menu,QString name,QString key,std::function<void()> fn,QToolBar* bar=nullptr){
        auto a=menu->addAction(name);
        if(!key.isEmpty()) a->setShortcut(QKeySequence(key));
        connect(a,&QAction::triggered,this,fn);
        a->setToolTip(name+"   "+key);
        if(bar) bar->addAction(a);
        return a;
    };
    action(file,"Nuevo","Ctrl+N",[this]{
        if(!confirmClose()) return;
        d.resetNew();
        d.commit();
        timeline->follow();
    });
    action(file,"Abrir","Ctrl+O",[this]{open();},toolbar);
    action(file,"Guardar","Ctrl+S",[this]{save();},toolbar);
    action(file,"Guardar como…","Ctrl+Shift+S",[this]{save(true);});
    action(file,"Importar…","Ctrl+Shift+I",[this]{
        stop();
        importMedia(QFileDialog::getOpenFileNames(this,"Importar medios",QDir::currentPath()));
    },toolbar);
    action(file,"Renderizar…","Ctrl+M",[this]{render();},toolbar);
    toolbar->addSeparator();
    auto undo=action(edit,"Deshacer","Ctrl+Z",[this]{d.undoEdit();},toolbar);
    auto redo=action(edit,"Rehacer","Ctrl+Y",[this]{d.redoEdit();},toolbar);
    connect(&d,&Document::stateChanged,this,[this,undo,redo]{
        undo->setEnabled(d.undo.canUndo());
        redo->setEnabled(d.undo.canRedo());
    });
    action(edit,"Dividir","S",[this]{d.splitAtCursor();},toolbar);
    action(edit,"Eliminar","Del",[this]{d.deleteSelected();});
    action(edit,"Cortar","Ctrl+X",[this]{d.cutSelected();});
    action(edit,"Copiar","Ctrl+C",[this]{d.copySelected();});
    action(edit,"Pegar","Ctrl+V",[this]{d.paste();});
    action(edit,"Seleccionar todo","Ctrl+A",[this]{d.selectAll();});
    action(edit,"Agrupar","G",[this]{d.groupSelected();});
    action(edit,"Desagrupar","U",[this]{d.ungroupSelected();});
    action(edit,"Recortar inicio","Alt+[",[this]{d.trimStartToCursor();});
    action(edit,"Recortar final","Alt+]",[this]{d.trimEndToCursor();});
    action(edit,"Recortar a selección","Ctrl+T",[this]{d.trimToLoop();});
    action(edit,"Eliminar pista activa","",[this]{d.deleteSelectedTrack();});
    action(insert,"Pista de vídeo","Ctrl+Shift+Q",[this]{d.addTrack(TrackType::Video);});
    action(insert,"Pista de audio","Ctrl+Q",[this]{d.addTrack(TrackType::Audio);});
    action(insert,"Marcador","M",[this]{d.addMarker();},toolbar);
    toolbar->addSeparator();
    auto toggle=[&](QString name,QString key,bool& flag){
        auto a=action(options,name,key,[&flag]{flag=!flag;},toolbar);
        a->setCheckable(true);
        a->setChecked(flag);
    };
    toggle("Ajuste","F8",d.snapping);
    toggle("Ripple","Ctrl+L",d.autoRipple);
    toggle("Ignorar grupos","Ctrl+Shift+U",d.ignoreGrouping);
    toggle("Bucle","Q",d.loopPlayback);
    auto crossfade=action(options,"Fundidos cruzados automáticos","Ctrl+Shift+X",[this]{
        d.checkpoint("Fundidos cruzados automáticos");
        d.data.autoCrossfade=!d.data.autoCrossfade;
        d.commit();
    });
    crossfade->setCheckable(true);
    connect(&d,&Document::changed,this,[this,crossfade]{crossfade->setChecked(d.data.autoCrossfade);});
    auto smooth=action(options,"Suavizar huecos de vídeo de 50–65 fps","",[this]{
        d.checkpoint("Suavizar huecos");
        d.data.smoothGaps=!d.data.smoothGaps;
        d.commit();
    });
    smooth->setCheckable(true);
    smooth->setToolTip("Mezcla imágenes vecinas cuando faltan fotogramas. Puede dejar una doble imagen en movimiento.");
    connect(&d,&Document::changed,this,[this,smooth]{smooth->setChecked(d.data.smoothGaps);});
    auto help=menuBar()->addMenu("A&yuda");
    action(help,"Acerca de Nevada","",[this]{
        QMessageBox::about(this,"Acerca de Nevada",QString("Nevada %1\nEditor de vídeo multipista para Windows x64\nQt %2 · FFmpeg %3")
            .arg(QCoreApplication::applicationVersion(),qVersion(),av_version_info()));
    });
    auto hw=options->addAction("Decodificación por hardware");
    hw->setCheckable(true);
    hw->setChecked(true);
    connect(hw,&QAction::toggled,&player,&PlaybackEngine::setHardwareDecode);
    auto seek=[this](Time t){stop(); d.setCursor(t);};
    action(nav,"|◀ Inicio","Ctrl+Home",[seek]{seek(0);},transport);
    auto space=action(nav,"▶  Reproducir / detener","Space",[this]{
        if(player.isPlaying()) stop(true); else play(1);
    },transport);
    space->setShortcuts({Qt::Key_Space,Qt::Key_F12});
    auto pause=action(nav,"Ⅱ  Pausa","Return",[this]{
        if(player.isPlaying()) stop(); else play(1);
    },transport);
    pause->setShortcuts({Qt::Key_Return,Qt::Key_Enter});
    action(nav,"■  Detener","Esc",[this]{stop(true);},transport);
    action(nav,"Final ▶|","Ctrl+End",[this,seek]{seek(d.data.duration());},transport);
    action(nav,"Retroceder","J",[this]{play(player.isPlaying()?std::max(-8.,std::min(-1.,player.speed()*2)):-1);});
    action(nav,"Pausa","K",[this]{stop();});
    action(nav,"Avanzar","L",[this]{play(player.isPlaying()?std::min(8.,std::max(1.,player.speed()*2)):1);});
    action(nav,"Anterior","Left",[this,seek]{seek(d.snap(d.cursor-d.frameTime()));});
    action(nav,"Siguiente","Right",[this,seek]{seek(d.snap(d.cursor+d.frameTime()));});
    action(nav,"Corte anterior","Ctrl+Left",[this,seek]{seek(d.prevEditPoint(d.cursor));});
    action(nav,"Corte siguiente","Ctrl+Right",[this,seek]{seek(d.nextEditPoint(d.cursor));});
    action(nav,"Acercar","Up",[this]{timeline->zoom(1.5);});
    action(nav,"Alejar","Down",[this]{timeline->zoom(1/1.5);});
    timeline->pause=[this]{stop();};
    timeline->importFiles=[this](QStringList paths,Time t,int track){importMedia(paths,t,track);};
    connect(pool,&MediaPoolWidget::filesDropped,this,[this](QStringList paths){importMedia(paths);});
    connect(pool,&MediaPoolWidget::mediaActivated,this,[this](int id){
        stop();
        d.addMediaToTimeline(id,d.cursor,d.selectedTrackId);
        auto m=d.data.findMedia(id);
        if(m) d.setCursor(d.cursor+(m->isImage?5*kSecond:d.snap(m->duration)));
        timeline->setFocus();
    });
    connect(&d,&Document::changed,this,[this]{refresh();});
    connect(&d,&Document::cursorChanged,this,[this](Time t){
        if(!player.isPlaying()) player.requestFrame(t);
    });
    connect(preview,&PreviewWidget::resized,this,[this]{
        auto size=preview->videoRect().size().boundedTo(QSize(960,540));
        size=QSize(d.data.width,d.data.height).scaled(size,Qt::KeepAspectRatio);
        player.setPreviewSize(size.width(),size.height());
        preview->setInfo(QString("Proyecto   %1 × %2   ·   %3 fps").arg(d.data.width).arg(d.data.height).arg(d.data.fps.value()),
                         QString("Vista previa   %1 × %2").arg(size.width()&~1).arg(size.height()&~1));
    });
    connect(&player,&PlaybackEngine::frameReady,preview,[this](const QImage& img,qint64){
        preview->setFrame(img);
    });
    timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{
        if(!player.isPlaying()) return;
        Time pos=player.position();
        if((player.speed()<0 && pos<=0)||(player.speed()>0 && pos>=d.data.duration())) stop(true);
        else d.setCursor(d.snap(pos));
    });
    timer->setInterval(25);

    d.commit();
}

void MainWindow::play(double speed){
    if(!d.data.duration()) return;
    if(!player.isPlaying()) playStart=d.cursor;
    Time t=d.cursor;
    if(d.loopPlayback && d.hasLoop() && (t<d.loopStart||t>=d.loopEnd)) t=d.loopStart;
    else if(speed>0 && t>=d.data.duration()) t=0;
    player.play(t,speed,d.loopPlayback,d.loopStart,d.loopEnd);
    timer->start();
}

void MainWindow::stop(bool rewind){
    if(!player.isPlaying()) return;
    timer->stop();
    player.stop();
    d.setCursor(rewind?playStart:d.snap(player.position()));
    player.requestFrame(d.cursor);
}

void MainWindow::refresh(){
    setWindowTitle((d.filePath.isEmpty()?"Sin título":QFileInfo(d.filePath).fileName())+
                   (d.modified?" *":"")+"  —  Nevada "+QCoreApplication::applicationVersion());
    player.setProject(std::make_shared<ProjectData>(d.data));
    if(!player.isPlaying()) player.requestFrame(d.cursor);
    preview->setProjectAspect(double(d.data.width)/d.data.height);
    emit preview->resized();
    bool rebuild=pool->count()!=int(d.data.media.size());
    for(int i=0;!rebuild && i<pool->count();++i)
        rebuild=pool->item(i)->data(Qt::UserRole).toInt()!=d.data.media[i].id;
    if(rebuild){
        pool->clearMedia();
        for(auto& m:d.data.media) pool->addMedia(m,MediaProbe::thumbnail(m,128,72));
    }
    statusBar()->showMessage(QString("%1 medios     •     %2 pistas     •     Duración   %3     |     Rueda para zoom   ·   Mayús + rueda para desplazarte")
        .arg(d.data.media.size()).arg(d.data.tracks.size()).arg(formatTimecode(d.data.duration(),d.data.fps)));
}

void MainWindow::importMedia(QStringList files,Time at,int track){
    stop();
    for(auto path:files){
        if(!QFileInfo(path).isFile()) continue;
        MediaInfo m;
        QString error;
        if(!MediaProbe::probe(path,m,&error)){
            QMessageBox::warning(this,"Importar",path+"\n"+error);
            continue;
        }
        d.checkpoint("Import");
        m.id=d.data.newId();
        d.data.media.push_back(m);
        pool->addMedia(m,MediaProbe::thumbnail(m,128,72));
        d.commit();
        if(at>=0){
            d.addMediaToTimeline(m.id,at,track);
            at+=m.isImage?5*kSecond:d.snap(m.duration);
        }
    }
}

bool MainWindow::save(bool choose){
    QString path=d.filePath;
    if(choose||path.isEmpty()) path=QFileDialog::getSaveFileName(this,"Guardar proyecto",QDir::currentPath(),"Nevada (*.nevada)");
    if(path.isEmpty()) return false;
    if(!path.endsWith(".nevada",Qt::CaseInsensitive)) path+=".nevada";
    QSaveFile out(path);
    auto data=QJsonDocument(d.data.toJson()).toJson();
    if(!out.open(QIODevice::WriteOnly)||out.write(data)!=data.size()||!out.commit()){
        QMessageBox::warning(this,"Guardar",out.errorString());
        return false;
    }
    d.filePath=path;
    d.modified=false;
    refresh();
    return true;
}

bool MainWindow::confirmClose(){
    stop();
    if(!d.modified) return true;
    auto answer=QMessageBox::question(this,"Nevada","¿Guardar los cambios del proyecto?",
        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
    return answer==QMessageBox::Discard || (answer==QMessageBox::Save && save());
}

void MainWindow::closeEvent(QCloseEvent* e){
    if(confirmClose()) e->accept(); else e->ignore();
}

void MainWindow::open(){
    if(!confirmClose()) return;
    QString path=QFileDialog::getOpenFileName(this,"Abrir proyecto",QDir::currentPath(),"Nevada (*.nevada)");
    if(path.isEmpty()) return;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)){QMessageBox::warning(this,"Abrir",file.errorString());return;}
    auto obj=QJsonDocument::fromJson(file.readAll()).object();
    auto data=ProjectData::fromJson(obj);
    if(obj["format"]!="nevada-project"||obj["version"].toInt()!=1||data.fps.value()<1||
       data.fps.value()>240||data.width<16||data.height<16||data.sampleRate!=48000){
        QMessageBox::warning(this,"Abrir","Formato de proyecto no válido.");
        return;
    }
    for(auto& m:data.media){
        if(!QFileInfo(m.path).isFile()||!MediaProbe::probe(m.path,m)){
            QMessageBox::warning(this,"Medio no disponible",m.path);
            return;
        }
    }
    pool->clearMedia();
    d.resetNew();
    d.data=std::move(data);
    d.filePath=path;
    d.selectedTrackId=d.data.tracks.empty()?0:d.data.tracks.front().id;
    d.commit();
    timeline->follow();
}

void MainWindow::render(){
    stop();
    if(!d.data.duration()){
        QMessageBox::information(this,"Renderizar","Añade un clip a la línea de tiempo.");
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle("Renderizar a MP4");
    QFormLayout form(&dialog);
    QComboBox format,encoder;
    format.addItems({"UHD   3840 × 2160   60 fps","HD   1920 × 1080   60 fps","HD   1920 × 1080   30 fps"});
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for(auto option:Renderer::availableEncoders()) encoder.addItem(option.label,option.name);
    QApplication::restoreOverrideCursor();
    if(!encoder.count()){
        QMessageBox::warning(this,"Renderizar","No se detectó ningún codificador.");
        return;
    }
    QSpinBox bitrate;
    bitrate.setRange(1,500);
    bitrate.setValue(80);
    bitrate.setSuffix(" Mb/s");
    QCheckBox region("Solo la selección de tiempo"),audio("Audio AAC estéreo"),hardware("Decodificación por hardware");
    region.setEnabled(d.hasLoop());
    audio.setChecked(true);
    hardware.setChecked(true);
    form.addRow("Formato",&format);
    form.addRow("Codificador",&encoder);
    form.addRow("Tasa de vídeo",&bitrate);
    form.addRow(&audio);
    form.addRow(&hardware);
    form.addRow(&region);
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    buttons.button(QDialogButtonBox::Save)->setText("Elegir destino…");
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(!dialog.exec()) return;
    QString dest=QFileDialog::getSaveFileName(this,"Renderizar",QDir::current().filePath("Nevada.mp4"),"Vídeo (*.mp4)");
    if(dest.isEmpty()) return;
    if(!dest.endsWith(".mp4",Qt::CaseInsensitive)){
        QMessageBox::warning(this,"Renderizar","El destino debe terminar en .mp4");
        return;
    }
    for(auto& m:d.data.media) if(QFileInfo(dest)==QFileInfo(m.path)){
        QMessageBox::warning(this,"Renderizar","Elige un destino distinto del material original.");
        return;
    }
    QTemporaryDir temp(QFileInfo(dest).absolutePath()+"/.nevada-XXXXXX");
    if(!temp.isValid()){QMessageBox::warning(this,"Renderizar",temp.errorString());return;}

    RenderSettings settings;
    settings.path=temp.filePath("render.mp4");
    settings.encoder=encoder.currentData().toString();
    if(format.currentIndex()){settings.width=1920;settings.height=1080;}
    if(format.currentIndex()==2) settings.fps={30,1};
    settings.bitrateMbps=bitrate.value();
    settings.audio=audio.isChecked();
    settings.hwDecode=hardware.isChecked();
    settings.start=region.isChecked()?d.loopStart:0;
    settings.end=region.isChecked()?d.loopEnd:d.data.duration();
    Renderer job(std::make_shared<ProjectData>(d.data),settings);
    QProgressDialog progress("Preparando vídeo…","Cancelar",0,100,this);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumWidth(380);
    QEventLoop loop;
    bool ok=false;
    QString error;
    connect(&progress,&QProgressDialog::canceled,&loop,[&]{job.cancel();loop.quit();});
    connect(&job,&Renderer::progress,&progress,[&](int n,int total,double fps){
        progress.setLabelText(QString("%1    ·    %2 / %3    ·    Procesando %4 fotogramas/s").arg(settings.encoder).arg(n).arg(total).arg(fps,0,'f',1));
        progress.setValue(int(100.0*n/total));
    });
    connect(&job,&Renderer::done,&loop,[&](bool success,QString message){
        ok=success;
        error=message;
        loop.quit();
    });
    progress.show();
    job.start();
    loop.exec();
    job.wait();
    progress.hide();
    if(progress.wasCanceled()) return;
    if(!ok){QMessageBox::warning(this,"Renderizar",error);return;}
    if(!MoveFileExW(reinterpret_cast<LPCWSTR>(settings.path.utf16()),reinterpret_cast<LPCWSTR>(dest.utf16()),
                    MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        temp.setAutoRemove(false);
        QMessageBox::warning(this,"No se pudo mover el vídeo","Vídeo guardado en "+settings.path);
        return;
    }
    QMessageBox::information(this,"Renderizado terminado",dest);
}
