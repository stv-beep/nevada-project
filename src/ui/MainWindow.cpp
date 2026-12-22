#include "MainWindow.h"
#include "ui/Language.h"
#include "ui/ClipColorEditor.h"
#include "ui/MulticamEditor.h"
#include "MediaPoolWidget.h"
#include "ui/MasterMeter.h"
#include "PreviewWidget.h"
#include "TimelineWidget.h"
#include "media/MediaProbe.h"
#include "engine/Renderer.h"
#include "engine/Compositor.h"
#include <QCollator>
#include <QtWidgets>

MainWindow::MainWindow(bool offerRecovery):
    storage((QCoreApplication::arguments().contains("--ui-test")?QDir::currentPath():QCoreApplication::applicationDirPath())+"/data"),
    proxies(storage+"/proxies"){
    QDir().mkpath(storage+"/recovery");
    d.stillFrames = std::clamp(QSettings(storage + "/settings.ini", QSettings::IniFormat)
        .value("editing/stillFrames").toInt(), 0, 14400);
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
    action(file, Ui::text("Importar secuencia de fotos…"), "", [this] {
        stop();
        const auto folder = QFileDialog::getExistingDirectory(this, Ui::text("Elige la carpeta de fotos"),
            QDir::currentPath(), QFileDialog::ShowDirsOnly);
        if (!folder.isEmpty()) importTimelapse(folder);
    });
    action(file,Ui::text("Renderizar…"),"Ctrl+M",[this]{render();},toolbar);
    action(file, Ui::text("Cola de exportación…"), "", [this] { showExportQueue(this); })
        ->setObjectName("openExportQueue");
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
    action(options, Ui::text("Duración de las fotos nuevas…"), "", [this] { pickStillDuration(false); });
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
    auto* multicam = action(edit, Ui::text("Edición multicámara…"), "", [this, hw] {
        const auto selection = d.multicamSelection();
        if (!selection) {
            QMessageBox::information(this, Ui::text("Edición multicámara"),
                Ui::text("Selecciona con Ctrl dos o tres vídeos alineados, uno por pista de vídeo activa. Las tomas deben compartir un tramo sin solapes con otros vídeos en esas pistas."));
            return;
        }
        stop();
        auto source = std::make_shared<ProjectData>(d.data);
        if (useProxies->isChecked()) proxies.apply(*source);
        editMulticam(this, d, *selection, std::move(source), hw->isChecked());
    }, toolbar);
    multicam->setObjectName("multicam");
    multicam->setIconText(Ui::text("Multicámara"));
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
    timeline->importFiles=[this](QStringList paths,Time t,int track,bool newTracks){
        importMedia(paths,t,track,newTracks ? Document::ImportTarget::NewTracks : Document::ImportTarget::ExistingTracks);
    };
    connect(pool,&MediaPoolWidget::filesDropped,this,[this](QStringList paths){importMedia(paths);});
    connect(pool,&MediaPoolWidget::mediaActivated,this,[this](int id,bool newTracks){
        stop();
        const auto* medium = d.data.findMedia(id);
        if (!medium) return;
        const auto end = d.mediaEnd(*medium, d.cursor);
        d.addMediaToTimeline(id,d.cursor,d.selectedTrackId,newTracks);
        if (newTracks) timeline->showTrack(d.selectedTrackId);
        d.setCursor(end);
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
    int common = 0;
    const int size = int(d.data.media.size());
    while (common < std::min(pool->count(), size) &&
           pool->item(common)->data(Qt::UserRole).toInt() == d.data.media[common].id) ++common;
    while (pool->count() > common) delete pool->takeItem(pool->count() - 1);
    for (int i = common; i < size; ++i) {
        const auto& medium = d.data.media[i];
        pool->addMedia(medium, medium.isImage ? QImage() : MediaProbe::thumbnail(medium, 128, 72));
    }
    statusBar()->showMessage(QString(Ui::text("%1 medios     •     %2 pistas     •     Duración   %3     |     Rueda para zoom   ·   Mayús + rueda para desplazarte"))
        .arg(d.data.media.size()).arg(d.data.tracks.size()).arg(formatTimecode(d.data.duration(),d.data.fps)));
}

bool MainWindow::pickStillDuration(bool timelapse) {
    const auto initial = d.stillFrames > 0 ? d.stillFrames :
        timelapse ? 1 : std::max(1, int(timeToFrame(d.snap(5 * kSecond), d.data.fps)));
    bool accepted = false;
    const int frames = QInputDialog::getInt(this,
        timelapse ? Ui::text("Importar secuencia de fotos") : Ui::text("Duración de las fotos nuevas"),
        QString(Ui::text("Fotogramas por foto a %1 fps del proyecto")).arg(d.data.fps.value()),
        initial, 1, 14400, 1, &accepted);
    if (!accepted) return false;
    d.stillFrames = frames;
    QSettings(storage + "/settings.ini", QSettings::IniFormat).setValue("editing/stillFrames", frames);
    return true;
}

void MainWindow::importTimelapse(const QString& folder) {
    QStringList files;
    const auto entries = QDir(folder).entryInfoList(QDir::Files, QDir::NoSort);
    for (const auto& file : entries)
        if (MediaProbe::isImageFile(file.fileName())) files.push_back(file.absoluteFilePath());
    if (files.isEmpty()) {
        QMessageBox::information(this, Ui::text("Importar secuencia de fotos"),
            Ui::text("No hay fotos compatibles en la carpeta elegida."));
        return;
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::sort(files.begin(), files.end(), [&](const QString& left, const QString& right) {
        const int order = collator.compare(left, right);
        return order == 0 ? left < right : order < 0;
    });
    if (pickStillDuration(true)) importMedia(files, d.cursor, 0, Document::ImportTarget::Timelapse);
}

void MainWindow::importMedia(QStringList files, Time at, int track, Document::ImportTarget target) {
    stop();
    if (files.isEmpty()) return;
    std::vector<MediaInfo> media;
    media.reserve(files.size());
    QStringList failures;
    int skipped = 0;
    {
        QProgressDialog progress(Ui::text("Leyendo medios…"), Ui::text("Cancelar"), 0, files.size(), this);
        progress.setWindowModality(Qt::ApplicationModal);
        if (files.size() >= 80) progress.show();
        for (int i = 0; i < files.size(); ++i) {
            if (i % 16 == 0) {
                progress.setValue(i);
                if (progress.wasCanceled()) return;
            }
            const QFileInfo file(files[i]);
            MediaInfo item;
            QString error;
            if (file.isFile() && MediaProbe::probe(file.absoluteFilePath(), item, &error)) {
                media.push_back(std::move(item));
            } else {
                ++skipped;
                if (failures.size() < 12)
                    failures << file.fileName() + " · " + (error.isEmpty() ? Ui::text("Archivo no encontrado") : error);
            }
        }
        progress.setValue(files.size());
    }
    const auto imported = media.size();
    d.importMedia(std::move(media), at, track, target);
    if (imported && target == Document::ImportTarget::Timelapse) {
        timeline->showTrack(d.selectedTrackId);
        timeline->setFocus();
        statusBar()->showMessage(QString(Ui::text("%1 fotos insertadas · %2 fotogramas por foto"))
            .arg(imported).arg(d.stillFrames), 5000);
    }
    if (skipped) {
        QMessageBox warning(QMessageBox::Warning, Ui::text("Importar"),
            QString(Ui::text("Se omitieron %1 archivos que no se pudieron abrir.")).arg(skipped),
            QMessageBox::Ok, this);
        warning.setDetailedText(failures.join("\n"));
        warning.exec();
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

static std::optional<QHash<QString, QString>> indexRelinkFolder(QWidget* parent, const QString& folder,
                                                               const QHash<QString, int>& names) {
    QProgressDialog progress(Ui::text("Buscando medios en la carpeta…"), Ui::text("Cancelar"), 0, 0, parent);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.show();
    QHash<QString, QString> candidates;
    QDirIterator entries(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    int scanned = 0;
    while (entries.hasNext()) {
        if (scanned++ % 128 == 0) {
            QCoreApplication::processEvents();
            if (progress.wasCanceled()) return std::nullopt;
        }
        const QString candidate = entries.next();
        const QString name = entries.fileName().toCaseFolded();
        if (names.value(name) != 1) continue;
        auto found = candidates.find(name);
        if (found == candidates.end()) candidates.insert(name, candidate);
        else found.value().clear(); // Multiple matches need a manual choice.
    }
    return candidates;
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
    QHash<QString, int> names;
    for (const auto& medium : data.media) ++names[QFileInfo(medium.path).fileName().toCaseFolded()];
    QSet<int> audioSources, videoSources;
    for (const auto& track : data.tracks) {
        auto& sources = track.type == TrackType::Audio ? audioSources : videoSources;
        for (const auto& event : track.events) if (!event.title) sources.insert(event.mediaId);
    }
    QHash<QString, QString> folderMatches;
    QString lastFolder = projectDir.absolutePath();
    const auto dialogOptions = QCoreApplication::arguments().contains("--ui-test")
        ? QFileDialog::Options(QFileDialog::DontUseNativeDialog) : QFileDialog::Options();
    bool relinked=false;
    for(auto& medium:data.media){
        const QString original=medium.path;
        const QString fileName = QFileInfo(original).fileName();
        QString candidate=projectDir.absoluteFilePath(original);
        // Older projects could store paths relative to the application's working directory.
        if(!QFileInfo(candidate).isFile() && QFileInfo(original).isFile())
            candidate=QFileInfo(original).absoluteFilePath();
        MediaInfo probed;
        QString error;
        auto probe = [&](const QString& file, bool replacement) {
            probed=MediaInfo{};
            error.clear();
            if (!QFileInfo(file).isFile()) {
                error = Ui::text("Archivo no encontrado");
                return false;
            }
            if (!MediaProbe::probe(file, probed, &error)) return false;
            if (replacement && ((audioSources.contains(medium.id) && !probed.hasAudio) ||
                                (videoSources.contains(medium.id) && !probed.hasVideo))) {
                error = Ui::text("El archivo no contiene el vídeo o audio que necesita el proyecto.");
                return false;
            }
            return true;
        };
        if (!probe(candidate, false)) {
            const auto key = fileName.toCaseFolded();
            while (true) {
                const auto match = folderMatches.take(key);
                if (!match.isEmpty() && probe(match, true)) break;
                QMessageBox prompt(QMessageBox::Warning, Ui::text("Localizar medios"),
                    Ui::text("Localizar ") + fileName + "\n" + error, QMessageBox::Cancel, this);
                prompt.setTextFormat(Qt::PlainText);
                auto* folder = prompt.addButton(Ui::text("Buscar en carpeta…"), QMessageBox::ActionRole);
                auto* single = prompt.addButton(Ui::text("Elegir archivo…"), QMessageBox::ActionRole);
                prompt.exec();
                if (prompt.clickedButton() == folder) {
                    const auto selected = QFileDialog::getExistingDirectory(this, Ui::text("Buscar en carpeta…"),
                        lastFolder, dialogOptions | QFileDialog::ShowDirsOnly);
                    if (selected.isEmpty()) continue;
                    lastFolder = selected;
                    if (const auto indexed = indexRelinkFolder(this, selected, names)) {
                        folderMatches = *indexed;
                        if (folderMatches.value(key).isEmpty())
                            error = Ui::text("No hay una coincidencia única en la carpeta. Elige el archivo manualmente.");
                    }
                } else if (prompt.clickedButton() == single) {
                    const auto selected = QFileDialog::getOpenFileName(this, Ui::text("Localizar ") + fileName,
                        lastFolder, Ui::text("Todos los archivos (*)"), nullptr, dialogOptions);
                    if (!selected.isEmpty() && probe(selected, true)) break;
                } else return;
            }
            relinked = true;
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

bool MainWindow::verifyNewTrackDrop() {
    Document document;
    auto media = d.data.media.front();
    media.id = document.data.newId();
    document.data.media.push_back(media);
    auto audio = media;
    audio.id = document.data.newId();
    audio.hasVideo = false;
    document.data.media.push_back(audio);
    const auto original = document.data.toJson();
    TimelineWidget widget(document);
    widget.pause = [] {};
    widget.resize(700, 360);
    const auto drop = [&](int id, QPoint at, Qt::KeyboardModifiers keys) {
        QMimeData mime;
        mime.setData(MediaPoolWidget::mimeType(), QByteArray::number(id));
        QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, keys);
        QApplication::sendEvent(&widget, &enter);
        QDropEvent event(at, Qt::CopyAction, &mime, Qt::LeftButton, keys);
        QApplication::sendEvent(&widget, &event);
        return enter.isAccepted() && event.isAccepted();
    };
    if (!drop(media.id, {220, 65}, Qt::ShiftModifier) || document.data.tracks.size() != 4) return false;
    const auto& video = document.data.tracks.front();
    const auto& sound = document.data.tracks.back();
    if (video.type != TrackType::Video || sound.type != TrackType::Audio ||
        video.events.size() != 1 || sound.events.size() != 1 ||
        !video.events.front().groupId || video.events.front().groupId != sound.events.front().groupId ||
        video.events.front().start != sound.events.front().start ||
        !document.data.tracks[1].events.empty() || !document.data.tracks[2].events.empty())
        return false;
    document.undoEdit();
    if (document.data.toJson() != original || !drop(audio.id, {220, 250}, Qt::NoModifier)) return false;
    const auto& tracks = document.data.tracks;
    if (tracks.size() != 3 || tracks.back().type != TrackType::Audio || tracks.back().events.size() != 1 ||
        tracks.back().events.front().mediaId != audio.id || !tracks[1].events.empty()) return false;
    document.undoEdit();
    return document.data.toJson() == original;
}

bool MainWindow::verifyTimelapse() {
    QTemporaryDir images(QDir::current().filePath("timelapse-XXXXXX"));
    if (!images.isValid()) return false;
    const std::array<QString, 3> names{"frame1.png", "frame2.png", "frame10.png"};
    const std::array<QColor, 3> colors{Qt::red, Qt::green, Qt::blue};
    QImage photo(160, 90, QImage::Format_RGB32);
    for (int i : {2, 0, 1}) {
        photo.fill(colors[i]);
        if (!photo.save(QDir(images.path()).filePath(names[i]))) return false;
    }

    MainWindow editor(false);
    auto& test = editor.d;
    test.data.fps = {30000, 1001};
    const auto frame = [&](int n) { return frameToTime(n, test.data.fps); };
    test.setCursor(frame(4));
    const auto before = test.data.toJson();
    bool durationPicked = false;
    QTimer::singleShot(0, &editor, [&] {
        if (auto* duration = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
            durationPicked = true;
            duration->setIntValue(1);
            duration->accept();
        }
    });
    editor.importTimelapse(images.path());
    if (!durationPicked || test.stillFrames != 1 || test.data.tracks.size() != 3 ||
        test.data.media.size() != 3 || test.data.duration() != frame(7)) {
        qWarning() << "Timelapse import" << durationPicked << test.stillFrames << test.data.tracks.size()
                   << test.data.media.size() << test.data.duration();
        return false;
    }

    const auto& clips = test.data.tracks.front().events;
    if (clips.size() != names.size()) return false;
    Compositor compositor(false);
    for (size_t i = 0; i < clips.size(); ++i) {
        const auto* medium = test.data.findMedia(clips[i].mediaId);
        if (!medium || medium->fileName() != names[i] || clips[i].start != frame(int(i) + 4) ||
            clips[i].end() != frame(int(i) + 5)) {
            qWarning() << "Timelapse clip" << i << (medium ? medium->fileName() : QString())
                       << clips[i].start << clips[i].end();
            return false;
        }
        const auto preview = compositor.compose(test.data, clips[i].start, 160, 90);
        if (preview.pixelColor(80, 45) != colors[i]) {
            qWarning() << "Timelapse preview" << i << preview.pixelColor(80, 45);
            return false;
        }
    }
    const auto saved = test.data.toJson();
    if (ProjectData::fromJson(saved).toJson() != saved) {
        qWarning() << "Timelapse save round trip";
        return false;
    }
    const auto source = test.data.media.front();
    test.undoEdit();
    if (test.data.toJson() != before) {
        qWarning() << "Timelapse undo";
        return false;
    }
    test.importMedia(std::vector<MediaInfo>(5000, source), frame(4), 0, Document::ImportTarget::Timelapse);
    const auto& batch = test.data.tracks.front().events;
    if (batch.size() != 5000 || test.data.duration() != frame(5004) ||
        batch[1999].end() != batch[2000].start || batch.back().start != frame(5003)) {
        qWarning() << "Timelapse large batch" << batch.size() << test.data.duration();
        return false;
    }
    test.undoEdit();
    return test.data.toJson() == before;
}

bool MainWindow::verifyMulticam() {
    MainWindow editor(false);
    auto& test = editor.d;
    test.data.media = {d.data.media.front()};
    test.data.media.front().id = test.data.newId();
    const auto frame = [&](int n) { return frameToTime(n, test.data.fps); };
    auto foot = [&](int mediaId, Time start, Time end, Time offset = 0) {
        Event clip;
        clip.id = test.data.newId();
        clip.mediaId = mediaId;
        clip.start = start;
        clip.length = end - start;
        clip.offset = offset;
        return clip;
    };
    const int group = test.data.newId();
    auto lead = foot(test.data.media.front().id, 0, frame(60));
    lead.groupId = group;
    lead.selected = true;
    test.data.tracks[0].events.push_back(lead);
    lead.id = test.data.newId();
    test.data.tracks[1].events.push_back(lead);
    for (const auto* path : {"camera-red.mp4", "camera-blue.mp4"}) {
        MediaInfo media;
        if (!MediaProbe::probe(QFileInfo(path).absoluteFilePath(), media)) return false;
        media.id = test.data.newId();
        test.data.media.push_back(media);
        Track track;
        track.id = test.data.newId();
        track.name = QString::fromLatin1(path);
        auto clip = foot(media.id, frame(6), frame(54), frame(5));
        clip.selected = true;
        track.events.push_back(clip);
        test.data.tracks.push_back(std::move(track));
    }
    test.commit();
    test.setCursor(frame(6));
    const auto before = test.data.toJson();
    auto* action = editor.findChild<QAction*>("multicam");
    const auto selection = test.multicamSelection();
    if (!action || !selection || selection->start != frame(6) || selection->end != frame(54)) return false;
    bool previewOK = false, keyboardOK = false, playOK = false;
    QElapsedTimer waiting;
    QTimer driver;
    int step = 0;
    connect(&driver, &QTimer::timeout, &editor, [&] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        if (waiting.elapsed() > 8000 || dialog->objectName() != "multicamEditor") {
            dialog->reject();
            return;
        }
        auto* red = dialog->findChild<QToolButton*>("multicamAngle2");
        auto* blue = dialog->findChild<QToolButton*>("multicamAngle3");
        auto* slider = dialog->findChild<QSlider*>("multicamPosition");
        auto* play = dialog->findChild<QPushButton*>("multicamPlay");
        const auto press = [dialog](int key) {
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
            QApplication::sendEvent(dialog, &event);
        };
        if (step == 0) {
            const auto pixel = [](const QToolButton* button) {
                const auto image = button->icon().pixmap(button->iconSize()).toImage();
                return image.pixelColor(image.width() / 2, image.height() / 2);
            };
            const auto r = pixel(red), b = pixel(blue);
            if (r.red() < 200 || b.blue() < 200) return;
            previewOK = dialog->windowTitle() == (Ui::activeLanguage() == Ui::Language::English
                ? "Multicam Editing" : Ui::text("Edición multicámara"));
            dialog->grab().save("multicam.png");
            press(Qt::Key_Space);
            ++step;
        } else if (slider->value() >= 12) {
            playOK = play->text() == Ui::text("Pausa");
            press(Qt::Key_2);
            keyboardOK = red->isChecked();
            slider->setValue(30);
            blue->click();
            dialog->findChild<QPushButton*>("multicamApply")->click();
        }
    });
    waiting.start();
    driver.start(25);
    action->trigger();
    driver.stop();
    if (!previewOK || !keyboardOK || !playOK) return false;
    const auto after = test.data.toJson();
    const auto& tracks = test.data.tracks;
    if (after["tracks"].toArray()[1] != before["tracks"].toArray()[1] ||
        tracks[0].events.size() != 2 || tracks[2].events.size() != 1 || tracks[3].events.size() != 1)
        return false;
    const auto& red = tracks[2].events.front();
    const auto& blue = tracks[3].events.front();
    if (red.start < frame(18) || red.end() != frame(36) ||
        blue.start != frame(36) || blue.end() != frame(54) ||
        blue.offset != frame(5) + frame(36) - frame(6) ||
        tracks[0].events.back().start != frame(54) || tracks[0].events.back().end() != frame(60))
        return false;
    Compositor compositor(false);
    const auto redFrame = compositor.compose(test.data, frame(35), 320, 180);
    const auto blueFrame = compositor.compose(test.data, frame(36), 320, 180);
    if (redFrame.pixelColor(160, 90).red() < 200 || blueFrame.pixelColor(160, 90).blue() < 200) return false;
    test.undoEdit();
    if (test.data.toJson() != before) return false;
    QTimer::singleShot(0, &editor, [] {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
    });
    action->trigger();
    return test.data.toJson() == before;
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
    {
        QTemporaryDir moved(QDir::current().filePath("relink-test-XXXXXX"));
        QDir root(moved.path());
        if (!moved.isValid() || !root.mkpath("media/nested")) return false;
        const auto first = root.filePath("media/first.mp4"), second = root.filePath("media/nested/second.mp4");
        const auto input = d.data.media.front().path;
        if (!QFile::copy(input, first) || !QFile::copy(input, second)) return false;
        auto relocated = d.data;
        relocated.media.front().path = "old/first.mp4";
        MediaInfo extra;
        extra.id = relocated.newId();
        extra.path = "old/second.mp4";
        relocated.media.push_back(extra);
        const auto projectPath = root.filePath("relocated.nevada");
        QFile fixture(projectPath);
        if (!fixture.open(QIODevice::WriteOnly) || fixture.write(QJsonDocument(relocated.toJson()).toJson()) < 0)
            return false;
        fixture.close();
        MainWindow reopened(false);
        QTimer wizard;
        int folderPrompts = 0, pickerAttempts = 0;
        connect(&wizard, &QTimer::timeout, &reopened, [&] {
            if (auto* message = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (folderPrompts++ == 0) {
                    for (auto* button : message->buttons()) {
                        if (button->text() == Ui::text("Buscar en carpeta…")) { button->click(); return; }
                    }
                }
                message->reject();
            } else if (auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                if (pickerAttempts++ == 0) {
                    picker->selectFile(root.filePath("media"));
                    static_cast<QDialog*>(picker)->accept();
                } else picker->reject();
            }
        });
        wizard.start(25);
        reopened.loadProject(projectPath);
        wizard.stop();
        if (folderPrompts != 1 || !reopened.d.modified || reopened.d.data.media.size() != 2 ||
            reopened.d.data.media[0].path != first || reopened.d.data.media[1].path != second) return false;
    }
    if (!verifyMulticam() || !verifyNewTrackDrop() || !verifyExportQueue() || !verifyTimelapse()) return false;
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
    dialog.setObjectName("exportSettings");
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
    region.setObjectName("renderTimeSelection");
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
    auto* enqueue = buttons.addButton(Ui::text("Añadir a la cola…"), QDialogButtonBox::ActionRole);
    auto* queue = buttons.addButton(QString(), QDialogButtonBox::ActionRole);
    enqueue->setObjectName("enqueueExport");
    queue->setObjectName("viewExportQueue");
    auto updateQueueCount = [this, queue] {
        queue->setText(QString(Ui::text("Cola (%1)…")).arg(exportQueue.size()));
    };
    updateQueueCount();
    form.addRow(&buttons);
    const Time current=std::clamp<Time>(d.cursor,0,std::max<Time>(0,d.data.duration()-d.frameTime()));
    auto snapshot=std::make_shared<ProjectData>(d.data);
    QString unavailableEncoder;
    auto updateAvailability = [&] {
        const auto& p = presets[format.currentIndex()];
        const bool canExport = p.still() || encoder.currentIndex() >= 0;
        buttons.button(QDialogButtonBox::Save)->setEnabled(canExport);
        enqueue->setEnabled(canExport);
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
    const auto chooseTask = [&](bool queued) -> std::optional<ExportTask> {
        const auto& preset = presets[format.currentIndex()];
        RenderSettings settings;
        preset.apply(settings);
        settings.stillImage = preset.still();
        settings.encoder = encoder.currentData().toString();
        settings.bitrateMbps = bitrate.value();
        settings.audio = audio.isChecked();
        settings.hwDecode = hardware.isChecked();
        settings.fastEncode = speed.currentIndex() == 1;
        settings.fastStart = fastStart.isChecked();
        settings.start = preset.still() ? current : (region.isChecked() ? d.loopStart : 0);
        settings.end = region.isChecked() ? d.loopEnd : d.data.duration();
        QWidget* parent = queued ? static_cast<QWidget*>(&dialog) : this;
        if (!preset.still() && timeToFrame(settings.end, settings.fps) <= timeToFrame(settings.start, settings.fps)) {
            QMessageBox::warning(parent, Ui::text("Exportar"), Ui::text("No hay nada que exportar en el intervalo seleccionado."));
            return std::nullopt;
        }
        const QString suffix = preset.still() ? ".png" : ".mp4";
        const auto filters = preset.still() ? Ui::text("Portada (*.png)") : Ui::text("Vídeo (*.mp4)");
        const auto stem = d.filePath.isEmpty() ? QString("Nevada") : QFileInfo(d.filePath).completeBaseName();
        const auto dimensions = QString("-%1x%2").arg(preset.width).arg(preset.height);
        auto options = queued ? QFileDialog::Options(QFileDialog::DontConfirmOverwrite) : QFileDialog::Options();
        if (QCoreApplication::arguments().contains("--ui-test")) options |= QFileDialog::DontUseNativeDialog;
        auto dest = QFileDialog::getSaveFileName(parent, Ui::text("Exportar"),
            QDir::current().filePath(stem + (queued ? dimensions : QString()) + suffix), filters, nullptr, options);
        if (dest.isEmpty()) return std::nullopt;
        if (!dest.endsWith(suffix, Qt::CaseInsensitive)) {
            QMessageBox::warning(parent, Ui::text("Exportar"), Ui::text("El destino debe terminar en ") + suffix);
            return std::nullopt;
        }
        settings.path = QFileInfo(dest).absoluteFilePath();
        const auto error = exportDestinationError(settings.path, queued);
        if (!error.isEmpty()) {
            QMessageBox::warning(parent, Ui::text("Exportar"), error);
            return std::nullopt;
        }
        auto project = std::make_shared<ProjectData>(*snapshot);
        project->fillFrame = fit.currentIndex() != 0;
        return ExportTask{std::move(project), std::move(settings)};
    };
    connect(enqueue, &QPushButton::clicked, &dialog, [&] {
        if (auto task = chooseTask(true)) {
            exportQueue.append(std::move(*task));
            updateQueueCount();
        }
    });
    connect(queue, &QPushButton::clicked, &dialog, [&] {
        showExportQueue(&dialog);
        updateQueueCount();
    });
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!dialog.exec()) return;
    if (const auto task = chooseTask(false)) {
        const auto result = runExport(*task, this);
        if (result.canceled) return;
        if (!result.error.isEmpty()) QMessageBox::warning(this, Ui::text("Exportar"), result.error);
        else QMessageBox::information(this,
            task->settings.stillImage ? Ui::text("Portada guardada") : Ui::text("Renderizado terminado"),
            task->settings.path);
    }
}
