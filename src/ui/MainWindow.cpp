#include "MainWindow.h"
#include "ui/Language.h"
#include "ui/ClipColorEditor.h"
#include "RenderUsage.h"
#include "MediaPoolWidget.h"
#include "ui/MasterMeter.h"
#include "PreviewWidget.h"
#include "TimelineWidget.h"
#include "media/MediaProbe.h"
#include "engine/Renderer.h"
#include "engine/Compositor.h"
#include <QtWidgets>
#include <windows.h>

MainWindow::MainWindow(bool offerRecovery):
    storage((QCoreApplication::arguments().contains("--ui-test")?QDir::currentPath():QCoreApplication::applicationDirPath())+"/data"),
    proxies(storage+"/proxies"){
    QDir().mkpath(storage+"/recovery");
    recoveryFile=storage+"/recovery/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".nevada";
    sessionLock=std::make_unique<QLockFile>(recoveryFile+".lock");
    sessionLock->setStaleLockTime(0);
    sessionLock->tryLock();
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
    auto media=panel(Ui::text("Medios del proyecto"),pool);
    auto hint=new QLabel(Ui::text("Arrastra archivos aquí   ·   Doble clic para insertar en el cursor"));
    hint->setStyleSheet("padding:8px; color:#bdbdbd");
    media->addWidget(hint);
    auto previewPane = new QWidget;
    auto previewRow = new QHBoxLayout(previewPane);
    previewRow->setContentsMargins(0, 0, 0, 0);
    previewRow->setSpacing(1);
    previewRow->addWidget(preview, 1);
    masterMeter = new MasterMeter;
    previewRow->addWidget(masterMeter);
    auto monitor=panel(Ui::text("Vista previa"),previewPane);
    auto controls=new QHBoxLayout;
    controls->setContentsMargins(6,2,6,2);
    canvas=new QComboBox;
    canvas->setToolTip(Ui::text("Formato del proyecto y de la vista previa"));
    canvas->addItem("16:9 · Horizontal",QSize(1920,1080));
    canvas->addItem("9:16 · Shorts",QSize(1080,1920));
    canvas->addItem(Ui::text("1:1 · Cuadrado"),QSize(1080,1080));
    framing=new QComboBox;
    framing->addItems({Ui::text("Ajustar"),Ui::text("Rellenar")});
    framing->setToolTip(Ui::text("Ajustar conserva la imagen completa. Rellenar recorta los bordes sin deformarla."));
    for(auto box:{canvas,framing}){
        box->setFocusPolicy(Qt::NoFocus);
        controls->addWidget(box);
    }
    connect(canvas,qOverload<int>(&QComboBox::activated),this,[this](int index){
        auto size=canvas->itemData(index).toSize();
        if(size==QSize(d.data.width,d.data.height)) return;
        stop();
        d.checkpoint(Ui::text("Formato del proyecto"));
        d.data.width=size.width();
        d.data.height=size.height();
        d.data.fillFrame=index!=0;
        d.commit();
    });
    connect(framing,qOverload<int>(&QComboBox::activated),this,[this](int index){
        if(bool(index)==d.data.fillFrame) return;
        stop();
        d.checkpoint(Ui::text("Encuadre del proyecto"));
        d.data.fillFrame=index!=0;
        d.commit();
    });
    controls->addWidget(new QLabel(Ui::text("Calidad")));
    quality=new QComboBox;
    quality->addItems({"Auto · 540p",Ui::text("Borrador · 360p"),Ui::text("Vista previa · 540p"),Ui::text("Buena · 720p"),Ui::text("Óptima · 1080p")});
    quality->setFocusPolicy(Qt::NoFocus);
    controls->addWidget(quality);
    useProxies=new QCheckBox("Proxies 4K");
    useProxies->setChecked(true);
    useProxies->setFocusPolicy(Qt::NoFocus);
    useProxies->setToolTip(Ui::text("Generar copias ligeras para la vista previa. El render siempre usa los originales."));
    controls->addWidget(useProxies);
    controls->addStretch();
    fpsLabel=new QLabel("— fps");
    fpsLabel->setMinimumWidth(75);
    fpsLabel->setToolTip(Ui::text("Fotogramas nuevos dibujados por segundo durante la reproducción"));
    controls->addWidget(fpsLabel);
    monitor->insertLayout(1,controls);
    proxyStatus=new QLabel;
    statusBar()->addPermanentWidget(proxyStatus);
    proxies.progress=[this]{proxyStatus->setText(proxies.status());};
    proxies.changed=[this]{
        proxies.progress();
        if(!player.isPlaying()) updatePreview();
        else proxyStatus->setText(proxies.status()+Ui::text(" · se aplicará al pausar"));
        timeline->update();
    };
    timeline->proxyPath=[this](const QString& path){return useProxies->isChecked()?proxies.lookup(path):QString();};
    connect(useProxies,&QCheckBox::toggled,this,[this]{stop();refresh();});
    connect(quality,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{
        emit preview->resized();
        updatePreview();
    });
    auto transport=new QToolBar;
    monitor->addWidget(transport);
    auto split=new QSplitter(Qt::Vertical);
    split->addWidget(panels);
    split->addWidget(timeline);
    panels->setSizes({530,730});
    split->setSizes({425,280});
    setCentralWidget(split);
    auto toolbar=addToolBar(Ui::text("Edición"));
    toolbar->setMovable(false);
    auto file=menuBar()->addMenu(Ui::text("&Archivo"));
    auto edit=menuBar()->addMenu(Ui::text("&Edición"));
    auto insert=menuBar()->addMenu(Ui::text("&Insertar"));
    auto nav=menuBar()->addMenu(Ui::text("&Reproducción"));
    auto options=menuBar()->addMenu(Ui::text("&Opciones"));
    auto action=[this](QMenu* menu,QString name,QString key,std::function<void()> fn,QToolBar* bar=nullptr){
        auto a=menu->addAction(name);
        if(!key.isEmpty()) a->setShortcut(QKeySequence(key));
        connect(a,&QAction::triggered,this,fn);
        a->setToolTip(name+"   "+key);
        if(bar) bar->addAction(a);
        return a;
    };
    action(file,Ui::text("Nuevo"),"Ctrl+N",[this]{
        if(!confirmClose()) return;
        clearBackup();
        masterMeter->reset();
        d.resetNew();
        d.commit();
        timeline->follow();
    });
    action(file,Ui::text("Abrir"),"Ctrl+O",[this]{open();},toolbar);
    action(file,Ui::text("Crear copia de recuperación"),"",[this]{
        pendingBackup=d.modified;
        autosave();
    })->setObjectName("backupNow");
    action(file,Ui::text("Recuperar autoguardado…"),"",[this]{
        auto path=QFileDialog::getOpenFileName(this,Ui::text("Recuperar autoguardado"),storage+"/recovery","Nevada (*.nevada)");
        if(!path.isEmpty() && confirmClose()) loadProject(path,true);
    });
    action(file,Ui::text("Guardar"),"Ctrl+S",[this]{save();},toolbar);
    action(file,Ui::text("Guardar como…"),"Ctrl+Shift+S",[this]{save(true);});
    action(file,Ui::text("Importar…"),"Ctrl+Shift+I",[this]{
        stop();
        importMedia(QFileDialog::getOpenFileNames(this,Ui::text("Importar medios"),QDir::currentPath()));
    },toolbar);
    action(file,Ui::text("Renderizar…"),"Ctrl+M",[this]{render();},toolbar);
    toolbar->addSeparator();
    auto undo=action(edit,Ui::text("Deshacer"),"Ctrl+Z",[this]{d.undoEdit();},toolbar);
    auto redo=action(edit,Ui::text("Rehacer"),"Ctrl+Y",[this]{d.redoEdit();},toolbar);
    connect(&d,&Document::stateChanged,this,[this,undo,redo]{
        undo->setEnabled(d.undo.canUndo());
        redo->setEnabled(d.undo.canRedo());
    });
    action(edit,Ui::text("Dividir"),"S",[this]{d.splitAtCursor();},toolbar);
    action(edit,Ui::text("Eliminar"),"Del",[this]{d.deleteSelected();});
    action(edit,Ui::text("Cortar"),"Ctrl+X",[this]{d.cutSelected();});
    action(edit,Ui::text("Copiar"),"Ctrl+C",[this]{d.copySelected();});
    action(edit,Ui::text("Pegar"),"Ctrl+V",[this]{d.paste();});
    action(edit,Ui::text("Añadir texto…"),"",[this]{timeline->addTitle(d.cursor,d.selectedTrackId);});
    action(edit,Ui::text("Seleccionar todo"),"Ctrl+A",[this]{d.selectAll();});
    action(edit,Ui::text("Agrupar"),"G",[this]{d.groupSelected();});
    action(edit,Ui::text("Desagrupar"),"U",[this]{
        statusBar()->showMessage(d.ungroupSelected()
            ? Ui::text("Clip desvinculado. Solo queda seleccionada la parte que elegiste.")
            : Ui::text("Haz clic en el vídeo o audio enlazado que quieras separar."),3000);
    });
    action(edit,Ui::text("Recortar inicio"),"Alt+[",[this]{d.trimStartToCursor();});
    action(edit,Ui::text("Recortar final"),"Alt+]",[this]{d.trimEndToCursor();});
    action(edit,Ui::text("Recortar a selección"),"Ctrl+T",[this]{d.trimToLoop();});
    action(edit,Ui::text("Eliminar pista activa"),"",[this]{d.deleteSelectedTrack();});
    auto addTrack=[this](TrackType type){
        stop();
        d.addTrack(type);
        timeline->showTrack(d.selectedTrackId);
        timeline->setFocus();
    };
    toolbar->addSeparator();
    auto video=action(insert,Ui::text("Añadir pista de vídeo"),"Ctrl+Shift+Q",[addTrack]{addTrack(TrackType::Video);},toolbar);
    auto audio=action(insert,Ui::text("Añadir pista de audio"),"Ctrl+Q",[addTrack]{addTrack(TrackType::Audio);},toolbar);
    video->setIconText(Ui::text("+ Vídeo"));
    audio->setIconText("+ Audio");
    toolbar->addSeparator();
    action(insert,Ui::text("Marcador"),"M",[this]{d.addMarker();},toolbar);
    auto* markers = createMarkerPanel();
    insert->addAction(markers->toggleViewAction());
    action(nav, Ui::text("Marcador anterior"), "Ctrl+Shift+Left", [this] {
        if (const auto at = d.adjacentMarker(false)) goToMarker(*at);
    });
    action(nav, Ui::text("Marcador siguiente"), "Ctrl+Shift+Right", [this] {
        if (const auto at = d.adjacentMarker(true)) goToMarker(*at);
    });
    toolbar->addSeparator();
    auto toggle=[&](QString name,QString key,bool& flag){
        auto a=action(options,name,key,[&flag]{flag=!flag;},toolbar);
        a->setCheckable(true);
        a->setChecked(flag);
    };
    toggle(Ui::text("Ajuste"),"F8",d.snapping);
    toggle("Ripple","Ctrl+L",d.autoRipple);
    toggle(Ui::text("Ignorar grupos"),"Ctrl+Shift+U",d.ignoreGrouping);
    toggle(Ui::text("Bucle"),"Q",d.loopPlayback);
    auto crossfade=action(options,Ui::text("Fundidos cruzados automáticos"),"Ctrl+Shift+X",[this]{
        d.checkpoint(Ui::text("Fundidos cruzados automáticos"));
        d.data.autoCrossfade=!d.data.autoCrossfade;
        d.commit();
    });
    crossfade->setCheckable(true);
    connect(&d,&Document::changed,this,[this,crossfade]{crossfade->setChecked(d.data.autoCrossfade);});
    auto smooth=action(options,Ui::text("Suavizar huecos de vídeo de 50–65 fps"),"",[this]{
        d.checkpoint(Ui::text("Suavizar huecos"));
        d.data.smoothGaps=!d.data.smoothGaps;
        d.commit();
    });
    smooth->setCheckable(true);
    smooth->setToolTip(Ui::text("Mezcla imágenes vecinas cuando faltan fotogramas. Puede dejar una doble imagen en movimiento."));
    connect(&d,&Document::changed,this,[this,smooth]{smooth->setChecked(d.data.smoothGaps);});
    auto languages=options->addMenu(Ui::text("Idioma / Language"));
    languages->setObjectName("languageMenu");
    auto languageGroup=new QActionGroup(languages);
    const auto addLanguage=[&](const QString& name,Ui::Language language){
        auto item=languages->addAction(name);
        languageGroup->addAction(item);
        item->setCheckable(true);
        item->setData(int(language));
        item->setChecked(Ui::preferredLanguage()==language);
        connect(item,&QAction::triggered,this,[this,language,languageGroup]{
            const auto previous=Ui::preferredLanguage();
            if(previous==language) return;
            if(!Ui::saveLanguage(language)){
                for(auto entry:languageGroup->actions())
                    entry->setChecked(entry->data().toInt()==int(previous));
                QMessageBox::warning(this,Ui::text("No se pudo cambiar el idioma"),
                    Ui::text("No se pudo guardar la preferencia de idioma."));
                return;
            }
            if(language!=Ui::activeLanguage())
                QMessageBox::information(this,Ui::text("Idioma / Language"),
                    Ui::text("Se aplicará al volver a abrir Nevada."));
        });
    };
    addLanguage("Español",Ui::Language::Spanish);
    addLanguage("English",Ui::Language::English);
    auto help=menuBar()->addMenu(Ui::text("A&yuda"));
    action(help,Ui::text("Acerca de Nevada"),"",[this]{
        QMessageBox::about(this,Ui::text("Acerca de Nevada"),QString(Ui::text("Nevada %1\nEditor de vídeo multipista para Windows x64\nQt %2 · FFmpeg %3"))
            .arg(QCoreApplication::applicationVersion(),qVersion(),av_version_info()));
    });
    auto hw=options->addAction(Ui::text("Decodificación por hardware"));
    hw->setCheckable(true);
    hw->setChecked(true);
    connect(hw,&QAction::toggled,&player,&PlaybackEngine::setHardwareDecode);
    auto seek=[this](Time t){stop(); d.setCursor(t);};
    action(nav,Ui::text("|◀ Inicio"),"Ctrl+Home",[seek]{seek(0);},transport);
    auto space=action(nav,Ui::text("▶  Reproducir / detener"),"Space",[this]{
        if(player.isPlaying()) stop(true); else play(1);
    },transport);
    space->setShortcuts({Qt::Key_Space,Qt::Key_F12});
    auto pause=action(nav,Ui::text("Ⅱ  Pausa"),"Return",[this]{
        if(player.isPlaying()) stop(); else play(1);
    },transport);
    pause->setShortcuts({Qt::Key_Return,Qt::Key_Enter});
    action(nav,Ui::text("■  Detener"),"Esc",[this]{stop(true);},transport);
    action(nav,Ui::text("Final ▶|"),"Ctrl+End",[this,seek]{seek(d.data.duration());},transport);
    action(nav,Ui::text("Retroceder"),"J",[this]{play(player.isPlaying()?std::max(-8.,std::min(-1.,player.speed()*2)):-1);});
    action(nav,Ui::text("Pausa"),"K",[this]{stop();});
    action(nav,Ui::text("Avanzar"),"L",[this]{play(player.isPlaying()?std::min(8.,std::max(1.,player.speed()*2)):1);});
    action(nav,Ui::text("Anterior"),"Left",[this,seek]{seek(d.snap(d.cursor-d.frameTime()));});
    action(nav,Ui::text("Siguiente"),"Right",[this,seek]{seek(d.snap(d.cursor+d.frameTime()));});
    action(nav,Ui::text("Corte anterior"),"Ctrl+Left",[this,seek]{seek(d.prevEditPoint(d.cursor));});
    action(nav,Ui::text("Corte siguiente"),"Ctrl+Right",[this,seek]{seek(d.nextEditPoint(d.cursor));});
    action(nav,Ui::text("Acercar"),"Up",[this]{timeline->zoom(1.5);});
    action(nav,Ui::text("Alejar"),"Down",[this]{timeline->zoom(1/1.5);});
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
        const int heights[]={540,360,540,720,1080};
        int h=heights[quality->currentIndex()];
        QSize limit(h*16/9,h);
        if(d.data.width<d.data.height) limit.transpose();
        if(quality->currentIndex()==0) limit=preview->videoRect().size().boundedTo(limit);
        auto size=QSize(d.data.width,d.data.height).scaled(limit,Qt::KeepAspectRatio);
        player.setPreviewSize(size.width(),size.height());
        preview->setInfo(QString(Ui::text("Proyecto   %1 × %2   ·   %3 fps")).arg(d.data.width).arg(d.data.height).arg(d.data.fps.value()),
                         QString(Ui::text("Vista previa   %1 × %2")).arg(size.width()&~1).arg(size.height()&~1));
    });
    connect(&player,&PlaybackEngine::frameReady,preview,[this](const QImage& img,qint64){
        preview->setFrame(img);
    });
    timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{
        if(!player.isPlaying()) return;
        masterMeter->showPeak(player.takeAudioPeak());
        if(fpsClock.elapsed()>=1000){
            auto elapsed=fpsClock.restart();
            double rate=preview->takePaintedFrames()*1000./std::max<qint64>(1,elapsed);
            fpsLabel->setText(QString("%1 fps").arg(rate,0,'f',1));
        }
        Time pos=player.position();
        if((player.speed()<0 && pos<=0)||(player.speed()>0 && pos>=d.data.duration())) stop(true);
        else d.setCursor(d.snap(pos));
    });
    timer->setInterval(25);
    auto backupTimer=new QTimer(this);
    connect(backupTimer,&QTimer::timeout,this,&MainWindow::autosave);
    backupTimer->start(30000);
    connect(&d,&Document::stateChanged,this,[this]{pendingBackup=d.modified;});
    if(offerRecovery && !QCoreApplication::arguments().contains("--ui-test")){
        QDir dir(storage+"/recovery");
        auto files=dir.entryInfoList({"*.nevada"},QDir::Files,QDir::Time);
        for(auto recent:files){
            if(recent.fileName().startsWith("restored-")) continue;
            QLockFile lock(recent.absoluteFilePath()+".lock");
            lock.setStaleLockTime(0);
            if(!lock.tryLock()) continue;
            QTimer::singleShot(0,this,[this,recent]{
                if(QMessageBox::question(this,Ui::text("Autoguardado disponible"),
                   Ui::text("¿Abrir una copia del montaje del ")+recent.lastModified().toString("dd/MM/yyyy HH:mm:ss")+Ui::text("?\nTambién puedes recuperarla desde Archivo."),
                   QMessageBox::Yes|QMessageBox::No)==QMessageBox::Yes) loadProject(recent.absoluteFilePath(),true);
            });
            break;
        }
    }

    d.commit();
}

void MainWindow::play(double speed){
    if(!d.data.duration()) return;
    if(!player.isPlaying()) playStart=d.cursor;
    Time t=d.cursor;
    if(d.loopPlayback && d.hasLoop() && (t<d.loopStart||t>=d.loopEnd)) t=d.loopStart;
    else if(speed>0 && t>=d.data.duration()) t=0;
    preview->takePaintedFrames();
    fpsClock.start();
    player.play(t,speed,d.loopPlayback,d.loopStart,d.loopEnd);
    timer->start();
}

void MainWindow::stop(bool rewind){
    if(!player.isPlaying()) return;
    timer->stop();
    fpsLabel->setText("— fps");
    proxies.progress();
    player.stop();
    masterMeter->stop(player.takeAudioPeak());
    Time position=d.snap(player.position());
    updatePreview();
    d.setCursor(rewind?playStart:position);
    player.requestFrame(d.cursor);
}

void MainWindow::refresh(){
    setWindowTitle((d.filePath.isEmpty()?Ui::text("Sin título"):QFileInfo(d.filePath).fileName())+
                   (d.modified?" *":"")+"  —  Nevada "+QCoreApplication::applicationVersion());
    proxies.sync(d.data,useProxies->isChecked());
    proxies.progress();
    canvas->setCurrentIndex(d.data.width==d.data.height?2:d.data.width<d.data.height?1:0);
    framing->setCurrentIndex(d.data.fillFrame?1:0);
    preview->setProjectAspect(double(d.data.width)/d.data.height);
    emit preview->resized();
    updatePreview();
    bool rebuild=pool->count()!=int(d.data.media.size());
    for(int i=0;!rebuild && i<pool->count();++i)
        rebuild=pool->item(i)->data(Qt::UserRole).toInt()!=d.data.media[i].id;
    if(rebuild){
        pool->clearMedia();
        for(auto& m:d.data.media) pool->addMedia(m,MediaProbe::thumbnail(m,128,72));
    }
    statusBar()->showMessage(QString(Ui::text("%1 medios     •     %2 pistas     •     Duración   %3     |     Rueda para zoom   ·   Mayús + rueda para desplazarte"))
        .arg(d.data.media.size()).arg(d.data.tracks.size()).arg(formatTimecode(d.data.duration(),d.data.fps)));
}

void MainWindow::importMedia(QStringList files,Time at,int track){
    stop();
    for(auto path:files){
        if(!QFileInfo(path).isFile()) continue;
        MediaInfo m;
        QString error;
        if(!MediaProbe::probe(QFileInfo(path).absoluteFilePath(),m,&error)){
            QMessageBox::warning(this,Ui::text("Importar"),path+"\n"+error);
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
    if(choose||path.isEmpty()) path=QFileDialog::getSaveFileName(this,Ui::text("Guardar proyecto"),QDir::currentPath(),"Nevada (*.nevada)");
    if(path.isEmpty()) return false;
    if(!path.endsWith(".nevada",Qt::CaseInsensitive)) path+=".nevada";
    QSaveFile out(path);
    auto data=QJsonDocument(d.data.toJson()).toJson();
    if(!out.open(QIODevice::WriteOnly)||out.write(data)!=data.size()||!out.commit()){
        QMessageBox::warning(this,Ui::text("Guardar"),out.errorString());
        return false;
    }
    clearBackup();
    d.filePath=path;
    d.modified=false;
    refresh();
    return true;
}

bool MainWindow::confirmClose(){
    stop();
    if(!d.modified) return true;
    auto answer=QMessageBox::question(this,"Nevada",Ui::text("¿Guardar los cambios del proyecto?"),
        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
    return answer==QMessageBox::Discard || (answer==QMessageBox::Save && save());
}

void MainWindow::closeEvent(QCloseEvent* e){
    if(confirmClose()){clearBackup();e->accept();} else e->ignore();
}

void MainWindow::open(){
    if(!confirmClose()) return;
    QString path=QFileDialog::getOpenFileName(this,Ui::text("Abrir proyecto"),QDir::currentPath(),"Nevada (*.nevada)");
    if(path.isEmpty()) return;
    loadProject(path);
}

void MainWindow::updatePreview(){
    auto snapshot=std::make_shared<ProjectData>(d.data);
    bool lightweight=quality->currentIndex()<=2;
    if(useProxies->isChecked() && lightweight) proxies.apply(*snapshot);
    if(!lightweight && !proxies.status().isEmpty()) proxyStatus->setText(Ui::text("Vista previa con originales"));
    else proxies.progress();
    player.setProject(snapshot);
    if(!player.isPlaying()) player.requestFrame(d.cursor);
}

void MainWindow::autosave(){
    if(!pendingBackup || !d.modified) return;
    auto obj=d.data.toJson();
    obj["recoverySource"]=d.filePath;
    obj["recoveryCursor"]=double(d.cursor);
    auto bytes=QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QSaveFile out(recoveryFile);
    if(!out.open(QIODevice::WriteOnly) || out.write(bytes)!=bytes.size() || !out.commit()){
        statusBar()->showMessage(Ui::text("Error de autoguardado: ")+out.errorString(),10000);
        return;
    }
    pendingBackup=false;
    statusBar()->showMessage(Ui::text("Copia de recuperación guardada a las ")+QTime::currentTime().toString("HH:mm:ss"),3500);
}

void MainWindow::clearBackup(){
    pendingBackup=false;
    if(QFile::exists(recoveryFile)) QFile::remove(recoveryFile);
}

void MainWindow::loadProject(QString path,bool recovery){
    path=QFileInfo(path).absoluteFilePath();
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)){QMessageBox::warning(this,Ui::text("Abrir"),path+"\n"+file.errorString());return;}
    auto obj=QJsonDocument::fromJson(file.readAll()).object();
    auto data=ProjectData::fromJson(obj);
    if(obj["format"]!="nevada-project"||obj["version"].toInt()!=1||data.fps.value()<1||
       data.fps.value()>240||data.width<16||data.height<16||data.sampleRate!=48000){
        QMessageBox::warning(this,Ui::text("Abrir"),Ui::text("Formato de proyecto no válido."));
        return;
    }
    const QString sourceProject=recovery?obj["recoverySource"].toString():path;
    const QDir projectDir=sourceProject.isEmpty()?QDir::current():QFileInfo(sourceProject).absoluteDir();
    bool relinked=false;
    for(auto& medium:data.media){
        const QString original=medium.path;
        QString candidate=projectDir.absoluteFilePath(original);
        // Older projects could store paths relative to the application's working directory.
        if(!QFileInfo(candidate).isFile() && QFileInfo(original).isFile())
            candidate=QFileInfo(original).absoluteFilePath();
        MediaInfo probed;
        while(true){
            QString error;
            probed=MediaInfo{};
            if(QFileInfo(candidate).isFile() && MediaProbe::probe(candidate,probed,&error)) break;
            if(error.isEmpty()) error=Ui::text("Archivo no encontrado");
            candidate=QFileDialog::getOpenFileName(this,
                Ui::text("Localizar ")+QFileInfo(original).fileName()+" · "+error,
                projectDir.absolutePath(),Ui::text("Todos los archivos (*)"));
            if(candidate.isEmpty()) return;
            relinked=true;
        }
        probed.id=medium.id;
        medium=std::move(probed);
    }
    file.close();
    if(path!=recoveryFile) clearBackup();
    pool->clearMedia();
    masterMeter->reset();
    d.resetNew();
    d.data=std::move(data);
    if(recovery){
        d.modified=true;
        QFileInfo old(path);
        if(old.absolutePath()==QFileInfo(recoveryFile).absolutePath() && old.fileName()!=QFileInfo(recoveryFile).fileName()
           && !old.fileName().startsWith("restored-")){
            QLockFile oldLock(path+".lock");
            oldLock.setStaleLockTime(0);
            if(oldLock.tryLock()) QFile::rename(path,old.absolutePath()+"/restored-"+old.fileName());
        }
        d.cursor=std::clamp<Time>(Time(obj["recoveryCursor"].toDouble()),0,d.data.duration());
    } else{
        d.filePath=path;
        d.modified=relinked;
    }
    d.selectedTrackId=d.data.tracks.empty()?0:d.data.tracks.front().id;
    d.commit();
    timeline->resetView();
}

// Run only with --ui-test in the isolated test directory.
bool MainWindow::verifySession(){
    if(!QCoreApplication::arguments().contains("--ui-test") || d.data.media.empty()) return false;
    const bool english=QCoreApplication::arguments().value(4)=="en";
    if((Ui::activeLanguage()==Ui::Language::English)!=english ||
       menuBar()->actions().front()->text()!=(english?"&File":"&Archivo")) return false;
    auto* clipLight = masterMeter->findChild<QPushButton*>("masterClip");
    if (!clipLight || clipLight->isEnabled() ||
        masterMeter->accessibleName() != (english ? "Stereo master meter" : "Medidor maestro estéreo"))
        return false;
    const auto silentMeter = masterMeter->grab().toImage();
    masterMeter->showPeak({0.6f, 1.0f});
    if (clipLight->isEnabled() || masterMeter->grab().toImage() == silentMeter) return false;
    masterMeter->showPeak({0.6f, 1.1f});
    masterMeter->stop({});
    if (!clipLight->isEnabled()) return false;
    clipLight->click();
    if (clipLight->isEnabled()) return false;
    constexpr QPoint volumeThumb(142, 178);
    constexpr QPoint boostedThumb(147, 178);
    const auto volumeBefore = d.data.toJson();
    auto volumeEvent = [this](QEvent::Type type, QPoint at, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, at, button, buttons, Qt::NoModifier);
        QApplication::sendEvent(timeline, &event);
    };
    volumeEvent(QEvent::MouseButtonPress, volumeThumb, Qt::LeftButton, Qt::LeftButton);
    volumeEvent(QEvent::MouseButtonRelease, volumeThumb, Qt::LeftButton, Qt::NoButton);
    if (volumeBefore != d.data.toJson()) return false;
    volumeEvent(QEvent::MouseButtonPress, volumeThumb, Qt::LeftButton, Qt::LeftButton);
    volumeEvent(QEvent::MouseMove, boostedThumb, Qt::NoButton, Qt::LeftButton);
    if (volumeBefore != d.data.toJson()) return false;
    volumeEvent(QEvent::MouseButtonRelease, boostedThumb, Qt::LeftButton, Qt::NoButton);
    if (std::abs(d.data.tracks[1].level - std::pow(10.0, 0.3)) > 0.0001) return false;
    d.undoEdit();
    if (volumeBefore != d.data.toJson()) return false;
    auto snapshot=d.data;
    proxies.apply(snapshot);
    if(snapshot.media.front().proxyPath.isEmpty() || !d.data.media.front().proxyPath.isEmpty()) return false;
    auto before=d.data.toJson();
    const auto cursor=d.cursor;
    d.addTrack(TrackType::Video);
    loadProject(recoveryFile,true);
    if(!d.modified || !d.filePath.isEmpty() || d.cursor!=cursor || before!=d.data.toJson()) return false;
    for(int i=0;i<quality->count();++i) quality->setCurrentIndex(i);
    quality->setCurrentIndex(0);
    canvas->activated(1);
    auto vertical=ProjectData::fromJson(d.data.toJson());
    if(vertical.width!=1080 || vertical.height!=1920 || !vertical.fillFrame ||
       preview->videoRect().width()>=preview->videoRect().height()) return false;
    framing->activated(0);
    if(d.data.fillFrame) return false;
    d.undoEdit();
    if(!d.data.fillFrame) return false;
    canvas->activated(2);
    if(d.data.width!=d.data.height || preview->videoRect().width()!=preview->videoRect().height()) return false;
    d.undoEdit();
    bool verified=false;
    QTimer::singleShot(0,this,[&]{
        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog) return;
        auto format=dialog->findChild<QComboBox*>("renderPreset");
        if(format){
            auto& preset=outputPresets()[format->currentIndex()];
            verified=preset.width==1080 && preset.height==1920 && preset.fps==60 &&
                dialog->windowTitle()==(english?"Export Video or Cover":"Exportar vídeo o portada");
            dialog->grab().save("shorts.png");
            auto fit=dialog->findChild<QComboBox*>("renderFit");
            fit->setCurrentIndex(0);
            format->setCurrentIndex(format->currentIndex()+1);
            verified=verified && fit->currentIndex()==0;
            auto* bitrate = dialog->findChild<QSpinBox*>("renderBitrate");
            auto* saved = dialog->findChild<QComboBox*>("savedExportPresets");
            bitrate->setValue(37);
            QTimer::singleShot(0, dialog, [] {
                if (auto* name = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
                    name->setTextValue("Smoke Shorts");
                    name->accept();
                }
            });
            dialog->findChild<QPushButton*>("saveExportPreset")->click();
            verified = verified && saved->currentText() == "Smoke Shorts";
            format->setCurrentIndex(format->count()-1);
            verified=verified && !dialog->findChild<QSpinBox*>()->isEnabled();
        }
        dialog->reject();
    });
    render();
    const QString presetKey = "export/presets";
    QSettings testSettings(storage + "/settings.ini", QSettings::IniFormat);
    auto testProfiles = testSettings.value(presetKey).toList();
    if (testProfiles.size() != 1) return false;
    auto unavailable = testProfiles.front().toMap();
    unavailable["name"] = "Smoke Unavailable";
    unavailable["encoder"] = "missing_test_encoder";
    testProfiles.append(unavailable);
    testSettings.setValue(presetKey, testProfiles);
    testSettings.sync();
    QTimer::singleShot(0, this, [&] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto* saved = dialog->findChild<QComboBox*>("savedExportPresets");
        const int missing = saved->findText("Smoke Unavailable");
        if (missing > 0) {
            saved->setCurrentIndex(missing);
            saved->activated(missing);
        }
        auto* destination = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
        verified = verified && missing > 0 && !destination->isEnabled();
        const int row = saved->findText("Smoke Shorts");
        verified = verified && row > 0;
        if (row > 0) {
            saved->setCurrentIndex(row);
            saved->activated(row);
            const int index = dialog->findChild<QComboBox*>("renderPreset")->currentIndex();
            verified = verified && destination->isEnabled() && outputPresets()[index].fps == 30 &&
                       dialog->findChild<QSpinBox*>("renderBitrate")->value() == 37 &&
                       dialog->findChild<QComboBox*>("renderFit")->currentIndex() == 0;
            QTimer::singleShot(0, dialog, [] {
                if (auto* confirm = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                    confirm->button(QMessageBox::Yes)->click();
            });
            dialog->findChild<QPushButton*>("deleteExportPreset")->click();
            verified = verified && saved->findText("Smoke Shorts") < 0;
        }
        dialog->reject();
    });
    render();
    testSettings.remove(presetKey);
    testSettings.sync();
    d.undoEdit();
    if(!verified || before!=d.data.toJson()) return false;
    auto* markerList = findChild<QDockWidget*>("markerPanel")->findChild<QTreeWidget*>();
    const int originalMarkers = markerList->topLevelItemCount();
    d.setCursor(200000);
    d.addMarker("Intro");
    d.setCursor(800000);
    d.addMarker("Solo");
    if (markerList->topLevelItemCount() != originalMarkers + 2 || d.adjacentMarker(false) != cursor) return false;
    d.renameMarker(0, "Opening");
    const auto markerProject = ProjectData::fromJson(d.data.toJson());
    if (markerProject.markers.front().name != "Opening" || markerList->topLevelItem(0)->text(0) != "Opening") return false;
    markerList->itemActivated(markerList->topLevelItem(0), 0);
    if (d.cursor != 200000 || d.adjacentMarker(true) != cursor) return false;
    d.deleteMarker(0);
    if (markerList->topLevelItemCount() != originalMarkers + 1) return false;
    for (int i = 0; i < 4; ++i) d.undoEdit();
    d.setCursor(cursor);
    if (before != d.data.toJson() || markerList->topLevelItemCount() != originalMarkers) return false;
    const int clipId = d.data.tracks.front().events.front().id;
    verified = false;
    QTimer::singleShot(0, this, [&] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        const auto controls = dialog->findChildren<QDoubleSpinBox*>();
        auto* image = dialog->findChild<QLabel*>("clipColorPreview");
        auto* original = dialog->findChild<QCheckBox*>();
        if (controls.size() == 4 && image && original && !image->pixmap(Qt::ReturnByValue).isNull()) {
            const auto beforeColor = image->pixmap(Qt::ReturnByValue).toImage();
            controls.front()->setValue(1.0);
            verified = image->pixmap(Qt::ReturnByValue).toImage() != beforeColor &&
                       dialog->windowTitle().startsWith(english ? "Color Correction" : "Corrección de color");
            original->setChecked(true);
            verified = verified && image->pixmap(Qt::ReturnByValue).toImage() == beforeColor;
        }
        dialog->accept();
    });
    editClipColor(this, d, clipId, snapshot.media.front().proxyPath, cursor);
    if (!verified || d.findEvent(clipId)->color.exposure != 100) return false;
    d.undoEdit();
    if (before != d.data.toJson()) return false;
    auto menu=findChild<QMenu*>("languageMenu");
    if(!menu || menu->actions().size()!=2) return false;
    QTimer::singleShot(0,this,[]{
        if(auto dialog=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) dialog->accept();
    });
    menu->actions()[english?0:1]->trigger();
    return Ui::preferredLanguage()!=Ui::activeLanguage();
}

void MainWindow::goToMarker(Time at) {
    stop();
    d.setCursor(at);
    timeline->follow();
}

QDockWidget* MainWindow::createMarkerPanel() {
    auto* dock = new QDockWidget(Ui::text("Marcadores"), this);
    dock->setObjectName("markerPanel");
    auto* body = new QWidget;
    auto* layout = new QVBoxLayout(body);
    auto* markers = new QTreeWidget;
    markers->setRootIsDecorated(false);
    markers->setHeaderLabels({Ui::text("Nombre"), Ui::text("Tiempo")});
    markers->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    markers->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    layout->addWidget(markers);
    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    auto* add = new QPushButton(Ui::text("Añadir…"));
    auto* rename = new QPushButton(Ui::text("Renombrar…"));
    auto* remove = new QPushButton(Ui::text("Eliminar"));
    for (auto* button : {add, rename, remove}) buttons->addWidget(button);
    auto selection = [markers] { return markers->indexOfTopLevelItem(markers->currentItem()); };
    auto updateButtons = [=] {
        rename->setEnabled(selection() >= 0);
        remove->setEnabled(selection() >= 0);
    };
    auto refreshMarkers = [this, markers, selection, updateButtons] {
        const bool sameSize = markers->topLevelItemCount() == int(d.data.markers.size());
        int index = 0;
        if (sameSize && std::all_of(d.data.markers.begin(), d.data.markers.end(), [&](const Marker& marker) {
            const auto* item = markers->topLevelItem(index++);
            return item->text(0) == marker.name && item->text(1) == formatTimecode(marker.time, d.data.fps);
        })) {
            updateButtons();
            return;
        }
        const QSignalBlocker block(markers);
        const int row = selection();
        markers->clear();
        for (const auto& marker : d.data.markers)
            new QTreeWidgetItem(markers, {marker.name, formatTimecode(marker.time, d.data.fps)});
        if (row >= 0 && markers->topLevelItemCount())
            markers->setCurrentItem(markers->topLevelItem(std::min(row, markers->topLevelItemCount() - 1)));
        updateButtons();
    };
    connect(&d, &Document::changed, dock, refreshMarkers);
    connect(markers, &QTreeWidget::itemSelectionChanged, dock, updateButtons);
    connect(markers, &QTreeWidget::itemActivated, dock, [this, markers](QTreeWidgetItem* item) {
        const int index = markers->indexOfTopLevelItem(item);
        if (index >= 0 && index < int(d.data.markers.size())) goToMarker(d.data.markers[index].time);
    });
    connect(add, &QPushButton::clicked, dock, [this] {
        stop();
        bool ok = false;
        const auto name = QInputDialog::getText(this, Ui::text("Añadir marcador"), Ui::text("Nombre"),
            QLineEdit::Normal, {}, &ok);
        if (ok) d.addMarker(name);
    });
    connect(rename, &QPushButton::clicked, dock, [this, selection] {
        const int index = selection();
        if (index < 0 || index >= int(d.data.markers.size())) return;
        bool ok = false;
        const auto name = QInputDialog::getText(this, Ui::text("Renombrar marcador"), Ui::text("Nombre"),
            QLineEdit::Normal, d.data.markers[index].name, &ok);
        if (ok) d.renameMarker(index, name);
    });
    connect(remove, &QPushButton::clicked, dock, [this, selection] { d.deleteMarker(selection()); });
    dock->setWidget(body);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    dock->hide();
    refreshMarkers();
    return dock;
}

void MainWindow::render(){
    stop(false);
    if(!d.data.duration()){
        QMessageBox::information(this,Ui::text("Renderizar"),Ui::text("Añade un clip a la línea de tiempo."));
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(Ui::text("Exportar vídeo o portada"));
    QFormLayout form(&dialog);
    QComboBox format,encoder,fit;
    format.setObjectName("renderPreset");
    encoder.setObjectName("renderEncoder");
    const auto& presets=outputPresets();
    int preferred=-1;
    auto matches=[&](const OutputPreset& p){
        return qint64(d.data.width)*p.height==qint64(d.data.height)*p.width;
    };
    for(const auto& p:presets){
        if(preferred<0 && matches(p)) preferred=format.count();
        format.addItem(QString("%1   %2 × %3   %4").arg(Ui::text(p.name)).arg(p.width).arg(p.height)
            .arg(p.still()?QString("PNG"):QString("%1 fps · MP4").arg(p.fps)));
    }
    format.setCurrentIndex(std::max(0,preferred));
    fit.setObjectName("renderFit");
    fit.addItems({Ui::text("Ajustar · imagen completa"),Ui::text("Rellenar · recortar bordes")});
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for(auto option:Renderer::availableEncoders()) encoder.addItem(option.label,option.name);
    QApplication::restoreOverrideCursor();
    if(!encoder.count()) format.setCurrentIndex(int(presets.size())-1);
    QComboBox speed;
    speed.addItems({Ui::text("Calidad habitual"),Ui::text("Rápido")});
    speed.setToolTip(Ui::text("Rápido reduce el trabajo del codificador. A igual tasa de bits puede perder detalle."));
    QCheckBox fastStart(Ui::text("Preparar MP4 para reproducir antes de terminar la descarga"));
    fastStart.setChecked(true);
    fastStart.setToolTip(Ui::text("Coloca el índice al principio del MP4. Desmárcalo para evitar la pasada final por el archivo."));
    QSpinBox bitrate;
    bitrate.setRange(1,500);
    bitrate.setValue(80);
    bitrate.setSuffix(" Mb/s");
    bitrate.setObjectName("renderBitrate");
    QCheckBox region(Ui::text("Solo la selección de tiempo")),audio(Ui::text("Audio AAC estéreo")),hardware(Ui::text("Decodificación por hardware"));
    region.setEnabled(d.hasLoop());
    audio.setChecked(true);
    hardware.setChecked(true);
    QLabel sample,caption;
    sample.setAlignment(Qt::AlignCenter);
    sample.setMinimumWidth(384);
    sample.setFixedHeight(224);
    sample.setStyleSheet("background:#161616");
    caption.setAlignment(Qt::AlignCenter);
    form.addRow(&sample);
    form.addRow(&caption);
    QComboBox saved;
    saved.setObjectName("savedExportPresets");
    QPushButton savePreset(Ui::text("Guardar preajuste…")), deletePreset(Ui::text("Eliminar"));
    savePreset.setObjectName("saveExportPreset");
    deletePreset.setObjectName("deleteExportPreset");
    savePreset.setAutoDefault(false);
    deletePreset.setAutoDefault(false);
    auto* presetControls = new QHBoxLayout;
    presetControls->addWidget(&saved, 1);
    presetControls->addWidget(&savePreset);
    presetControls->addWidget(&deletePreset);
    form.addRow(presetControls);
    saved.setAccessibleName(Ui::text("Preajustes de exportación"));
    const QString settingsPath = storage + "/settings.ini";
    const QString profileKey = "export/presets";
    QVariantList savedProfiles = QSettings(settingsPath, QSettings::IniFormat).value(profileKey).toList();
    auto showSavedProfiles = [&](int row = 0) {
        saved.clear();
        saved.addItem(Ui::text("Ajustes actuales"));
        for (const auto& entry : savedProfiles) saved.addItem(entry.toMap().value("name").toString());
        saved.setCurrentIndex(row);
        deletePreset.setEnabled(row > 0);
    };
    auto storeSavedProfiles = [&](const QVariantList& profiles) {
        QLockFile lock(storage + "/export-presets.lock");
        if (!lock.tryLock(250)) {
            QMessageBox::warning(&dialog, Ui::text("Preajustes de exportación"), Ui::text("No se pudieron guardar los preajustes."));
            return false;
        }
        QSettings settings(settingsPath, QSettings::IniFormat);
        const auto currentProfiles = settings.value(profileKey).toList();
        if (currentProfiles != savedProfiles) {
            savedProfiles = currentProfiles;
            showSavedProfiles();
            lock.unlock();
            QMessageBox::information(&dialog, Ui::text("Preajustes de exportación"),
                Ui::text("Los preajustes cambiaron en otra ventana. Revisa la lista actualizada."));
            return false;
        }
        if (profiles.isEmpty()) settings.remove(profileKey);
        else settings.setValue(profileKey, profiles);
        settings.sync();
        if (settings.status() == QSettings::NoError) {
            savedProfiles = profiles;
            return true;
        }
        lock.unlock();
        QMessageBox::warning(&dialog, Ui::text("Preajustes de exportación"), Ui::text("No se pudieron guardar los preajustes."));
        return false;
    };
    showSavedProfiles();
    form.addRow(Ui::text("Formato"),&format);
    form.addRow(Ui::text("Encuadre"),&fit);
    form.addRow(Ui::text("Codificador"),&encoder);
    form.addRow(Ui::text("Tasa de vídeo"),&bitrate);
    form.addRow(Ui::text("Perfil"),&speed);
    form.addRow(&fastStart);
    form.addRow(&audio);
    form.addRow(&hardware);
    form.addRow(&region);
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    buttons.button(QDialogButtonBox::Save)->setText(Ui::text("Elegir destino…"));
    form.addRow(&buttons);
    const Time current=std::clamp<Time>(d.cursor,0,std::max<Time>(0,d.data.duration()-d.frameTime()));
    auto snapshot=std::make_shared<ProjectData>(d.data);
    QString unavailableEncoder;
    auto updateAvailability = [&] {
        const auto& p = presets[format.currentIndex()];
        const bool canExport = p.still() || encoder.currentIndex() >= 0;
        buttons.button(QDialogButtonBox::Save)->setEnabled(canExport);
        savePreset.setEnabled(canExport);
        QString message = (p.still() ? Ui::text("Portada del fotograma ") : Ui::text("Encuadre en "))
            + formatTimecode(current, d.data.fps);
        if (!canExport)
            message = unavailableEncoder.isEmpty() ? Ui::text("No se detectó un codificador de vídeo.")
                : Ui::text("Codificador no disponible: ") + unavailableEncoder + "\n" + Ui::text("Elige otro codificador.");
        caption.setText(message);
    };
    auto showSample=[&]{
        const auto& p=presets[format.currentIndex()];
        snapshot->fillFrame=fit.currentIndex()!=0;
        auto size=QSize(p.width,p.height).scaled(384,224,Qt::KeepAspectRatio);
        Compositor previewFrame(true);
        sample.setPixmap(QPixmap::fromImage(previewFrame.compose(*snapshot,current,size.width()&~1,size.height()&~1)));
    };
    const OutputPreset* previous=nullptr;
    auto updateFormat=[&](bool useDefaults){
        const auto& p=presets[format.currentIndex()];
        if(useDefaults && (!previous || previous->width*p.height!=previous->height*p.width))
            fit.setCurrentIndex(matches(p)?int(d.data.fillFrame):int(p.width<=p.height));
        previous=&p;
        if(useDefaults && !p.still()) bitrate.setValue(p.bitrate);
        encoder.setEnabled(!p.still());
        bitrate.setEnabled(!p.still());
        speed.setEnabled(!p.still());
        fastStart.setEnabled(!p.still());
        audio.setEnabled(!p.still());
        hardware.setEnabled(!p.still());
        region.setEnabled(!p.still() && d.hasLoop());
        updateAvailability();
        showSample();
    };
    connect(&format,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[&]{updateFormat(true);});
    connect(&fit,qOverload<int>(&QComboBox::activated),&dialog,showSample);
    connect(&encoder,qOverload<int>(&QComboBox::activated),&dialog,[&]{
        unavailableEncoder.clear();
        updateAvailability();
    });
    connect(&saved, qOverload<int>(&QComboBox::activated), &dialog, [&](int row) {
        deletePreset.setEnabled(row > 0);
        if (row <= 0) return;
        const auto profile = savedProfiles.at(row - 1).toMap();
        const auto preset = std::find_if(presets.begin(), presets.end(), [&](const OutputPreset& candidate) {
            return candidate.width == profile.value("width").toInt() &&
                   candidate.height == profile.value("height").toInt() && candidate.fps == profile.value("fps").toInt();
        });
        if (preset == presets.end()) {
            QMessageBox::warning(&dialog, Ui::text("Preajustes de exportación"), Ui::text("El formato guardado ya no está disponible."));
            return;
        }
        const QSignalBlocker block(format);
        format.setCurrentIndex(int(preset - presets.begin()));
        fit.setCurrentIndex(int(profile.value("fill").toBool()));
        if (!preset->still()) {
            const auto codec = profile.value("encoder").toString();
            encoder.setCurrentIndex(encoder.findData(codec));
            unavailableEncoder = encoder.currentIndex() < 0 ? codec : QString();
            bitrate.setValue(profile.value("bitrate", preset->bitrate).toInt());
            speed.setCurrentIndex(int(profile.value("fast").toBool()));
            fastStart.setChecked(profile.value("fastStart", true).toBool());
            audio.setChecked(profile.value("audio", true).toBool());
            hardware.setChecked(profile.value("hardware", true).toBool());
        }
        updateFormat(false);
    });
    connect(&savePreset, &QPushButton::clicked, &dialog, [&] {
        bool ok = false;
        const auto initial = saved.currentIndex() > 0 ? saved.currentText() : QString();
        const auto name = QInputDialog::getText(&dialog, Ui::text("Guardar preajuste…"), Ui::text("Nombre"),
            QLineEdit::Normal, initial, &ok).trimmed().left(80);
        if (!ok || name.isEmpty()) return;
        const auto& preset = presets[format.currentIndex()];
        const QVariantMap profile{{"name", name}, {"width", preset.width}, {"height", preset.height},
            {"fps", preset.fps}, {"fill", fit.currentIndex() != 0}, {"encoder", encoder.currentData().toString()},
            {"bitrate", bitrate.value()}, {"fast", speed.currentIndex() == 1}, {"fastStart", fastStart.isChecked()},
            {"audio", audio.isChecked()}, {"hardware", hardware.isChecked()}};
        auto updated = savedProfiles;
        int index = 0;
        while (index < updated.size() && updated[index].toMap().value("name").toString().compare(name, Qt::CaseInsensitive))
            ++index;
        if (index == updated.size()) updated.append(profile);
        else {
            if (QMessageBox::question(&dialog, Ui::text("Guardar preajuste…"), Ui::text("¿Reemplazar el preajuste %1?").arg(name))
                != QMessageBox::Yes) return;
            updated[index] = profile;
        }
        if (storeSavedProfiles(updated)) showSavedProfiles(index + 1);
    });
    connect(&deletePreset, &QPushButton::clicked, &dialog, [&] {
        const int row = saved.currentIndex();
        if (row <= 0 || QMessageBox::question(&dialog, Ui::text("Preajustes de exportación"),
            Ui::text("¿Eliminar el preajuste %1?").arg(saved.currentText())) != QMessageBox::Yes) return;
        auto updated = savedProfiles;
        updated.removeAt(row - 1);
        if (storeSavedProfiles(updated)) showSavedProfiles();
    });
    updateFormat(true);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(!dialog.exec()) return;
    const auto& preset=presets[format.currentIndex()];
    QString suffix=preset.still()?".png":".mp4";
    QString dest=QFileDialog::getSaveFileName(this,Ui::text("Exportar"),QDir::current().filePath("Nevada"+suffix),
        preset.still()?Ui::text("Portada (*.png)"):Ui::text("Vídeo (*.mp4)"));
    if(dest.isEmpty()) return;
    if(!dest.endsWith(suffix,Qt::CaseInsensitive)){
        QMessageBox::warning(this,Ui::text("Exportar"),Ui::text("El destino debe terminar en ")+suffix);
        return;
    }
    for(auto& m:d.data.media) if(QFileInfo(dest)==QFileInfo(m.path)){
        QMessageBox::warning(this,Ui::text("Renderizar"),Ui::text("Elige un destino distinto del material original."));
        return;
    }
    snapshot->fillFrame=fit.currentIndex()!=0;
    if(preset.still()){
        QApplication::setOverrideCursor(Qt::WaitCursor);
        Compositor compositor(false);
        auto image=compositor.compose(*snapshot,current,preset.width,preset.height);
        QSaveFile file(dest);
        bool ok=file.open(QIODevice::WriteOnly) && image.save(&file,"PNG") && file.commit();
        QApplication::restoreOverrideCursor();
        if(ok) QMessageBox::information(this,Ui::text("Portada guardada"),dest);
        else QMessageBox::warning(this,Ui::text("No se pudo guardar la portada"),file.errorString());
        return;
    }
    QTemporaryDir temp(QFileInfo(dest).absolutePath()+"/.nevada-XXXXXX");
    if(!temp.isValid()){QMessageBox::warning(this,Ui::text("Renderizar"),temp.errorString());return;}

    RenderSettings settings;
    settings.path=temp.filePath("render.mp4");
    settings.encoder=encoder.currentData().toString();
    preset.apply(settings);
    settings.bitrateMbps=bitrate.value();
    settings.audio=audio.isChecked();
    settings.hwDecode=hardware.isChecked();
    settings.fastEncode=speed.currentIndex()==1;
    settings.fastStart=fastStart.isChecked();
    settings.start=region.isChecked()?d.loopStart:0;
    settings.end=region.isChecked()?d.loopEnd:d.data.duration();
    Renderer job(snapshot,settings);
    QDialog progress(this);
    progress.setWindowTitle(Ui::text("Renderizando vídeo"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumWidth(500);
    QVBoxLayout layout(&progress);
    QLabel phase(Ui::text("Preparando vídeo…")), position, composition, times;
    QLabel usageLabel(Ui::text("Midiendo CPU y GPU de Nevada…"));
    QProgressBar bar;
    bar.setRange(0,100);
    bar.setValue(0);
    QDialogButtonBox controls(QDialogButtonBox::Cancel);
    layout.addWidget(&phase);
    layout.addWidget(&bar);
    layout.addWidget(&position);
    layout.addWidget(&composition);
    layout.addWidget(&times);
    layout.addWidget(&usageLabel);
    layout.addWidget(&controls);
    QEventLoop loop;
    QElapsedTimer elapsed;
    RenderUsage usage;
    QTimer telemetry;
    bool ok=false, canceled=false, finishing=false;
    QString error;
    int processed=0, totalFrames=0;
    double rate=0;
    auto duration=[](qint64 seconds){
        return QString("%1:%2:%3").arg(seconds/3600,2,10,QChar('0'))
            .arg(seconds/60%60,2,10,QChar('0')).arg(seconds%60,2,10,QChar('0'));
    };
    auto updateTimes=[&]{
        const qint64 seconds=elapsed.elapsed()/1000;
        QString remaining=Ui::text("calculando…");
        if(finishing) remaining=Ui::text("finalizando MP4…");
        else if(seconds>=2 && rate>0 && processed<totalFrames)
            remaining="≈ "+duration(qint64(std::ceil((totalFrames-processed)/rate)));
        times.setText(Ui::text("Transcurrido ")+duration(seconds)+Ui::text("   ·   Restante ")+remaining);
    };
    connect(&controls,&QDialogButtonBox::rejected,&progress,&QDialog::reject);
    connect(&progress,&QDialog::rejected,&loop,[&]{canceled=true;job.cancel();});
    connect(&telemetry,&QTimer::timeout,&progress,[&]{
        updateTimes();
        usageLabel.setText(usage.sample());
    });
    connect(&job,&Renderer::progress,&progress,[&](int n,int total,double fps,qint64 timelineTime,
                                                   int layers,bool cpuComposition){
        processed=n;
        totalFrames=total;
        rate=fps;
        phase.setText(QString(Ui::text("%1   ·   %2 / %3   ·   %4 fotogramas/s"))
            .arg(settings.encoder).arg(n).arg(total).arg(fps,0,'f',1));
        position.setText(Ui::text("Línea de tiempo   ")+formatTimecode(timelineTime,d.data.fps)+Ui::text("   ·   Marcador naranja"));
        if(layers>1) composition.setText(QString(Ui::text("Solape   ·   %1 capas visibles")).arg(layers));
        else if(layers==1) composition.setText(Ui::text("1 capa de vídeo visible"));
        else composition.setText(Ui::text("Sin vídeo visible"));
        if(cpuComposition) composition.setText(composition.text()+Ui::text("   ·   Composición en CPU"));
        timeline->setRenderPosition(timelineTime);
        bar.setValue(std::min(99,int(100.0*n/total)));
        updateTimes();
    });
    connect(&job,&Renderer::finalizing,&progress,[&]{
        finishing=true;
        phase.setText(Ui::text("Escribiendo los últimos datos del MP4…"));
        position.clear();
        composition.clear();
        timeline->setRenderPosition(std::nullopt);
        updateTimes();
    });
    connect(&job,&Renderer::done,&loop,[&](bool success,QString message){
        ok=success;
        error=message;
        loop.quit();
    });
    elapsed.start();
    updateTimes();
    telemetry.start(1000);
    progress.show();
    job.start();
    loop.exec();
    job.wait();
    timeline->setRenderPosition(std::nullopt);
    progress.hide();
    if(canceled) return;
    if(!ok){QMessageBox::warning(this,Ui::text("Renderizar"),error);return;}
    if(!MoveFileExW(reinterpret_cast<LPCWSTR>(settings.path.utf16()),reinterpret_cast<LPCWSTR>(dest.utf16()),
                    MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        temp.setAutoRemove(false);
        QMessageBox::warning(this,Ui::text("No se pudo mover el vídeo"),Ui::text("Vídeo guardado en ")+settings.path);
        return;
    }
    QMessageBox::information(this,Ui::text("Renderizado terminado"),dest);
}
