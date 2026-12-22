#pragma once
#include "core/Document.h"
#include "engine/Playback.h"
#include "engine/Renderer.h"
#include <QMainWindow>
#include <QLockFile>
#include "media/ProxyQueue.h"
class QLabel;
class QComboBox;
class QCheckBox;
class QDockWidget;
class MediaPoolWidget;
class MasterMeter;
class PreviewWidget;
class TimelineWidget;

class MainWindow : public QMainWindow {
    Document d;
    PlaybackEngine player;
    MediaPoolWidget* pool;
    PreviewWidget* preview;
    MasterMeter* masterMeter;
    TimelineWidget* timeline;
    QTimer* timer;
    QComboBox *quality,*canvas,*framing;
    QCheckBox* useProxies;
    QLabel *proxyStatus,*fpsLabel;
    QElapsedTimer fpsClock;
    QString storage,recoveryFile;
    std::unique_ptr<QLockFile> sessionLock;
    ProxyQueue proxies;
    bool pendingBackup=false;
    void updatePreview();
    void autosave();
    void clearBackup();
    Time playStart=0;
    void play(double speed);
    void stop(bool rewind=false);
    void refresh();
    void importMedia(QStringList files, Time at = -1, int track = 0,
                     Document::ImportTarget target = Document::ImportTarget::ExistingTracks);
    void importTimelapse(const QString& folder);
    bool pickStillDuration(bool timelapse);
    bool save(bool choose=false);
    bool confirmClose();
    void open();
    void render();
    struct ExportTask {
        ProjectSnapshot project;
        RenderSettings settings;
    };
    struct ExportResult {
        QString error;
        bool canceled = false;
    };
    QList<ExportTask> exportQueue;
    void showExportQueue(QWidget* parent);
    ExportResult runExport(const ExportTask& task, QWidget* parent, int queueIndex = 0, int queueSize = 0);
    QString exportDestinationError(const QString& path, bool queueing) const;
    QDockWidget* createMarkerPanel();
    void goToMarker(Time at);
    bool verifyMulticam();
    bool verifyExportQueue();
    bool verifyNewTrackDrop();
    bool verifyTimelapse();
    void closeEvent(QCloseEvent*) override;
public:
    explicit MainWindow(bool offerRecovery=true);
    void loadProject(QString path,bool recovery=false);
    bool verifySession();
};
