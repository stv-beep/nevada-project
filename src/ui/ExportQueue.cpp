#include "ui/MainWindow.h"
#include "ui/Language.h"
#include "ui/RenderUsage.h"
#include "ui/TimelineWidget.h"
#include <QtWidgets>
#include <windows.h>

namespace {
QString pathKey(const QString& path) {
    const QFileInfo file(path);
    auto key = file.canonicalFilePath();
    if (key.isEmpty()) {
        const auto folder = QFileInfo(file.absolutePath()).canonicalFilePath();
        key = folder.isEmpty() ? file.absoluteFilePath() : QDir(folder).filePath(file.fileName());
    }
    return QDir::cleanPath(key).toCaseFolded();
}

bool usesSourcePath(const ProjectData& project, const QString& key) {
    return std::any_of(project.media.begin(), project.media.end(),
        [&](const MediaInfo& media) { return pathKey(media.path) == key; });
}

class ExportProgress : public QDialog {
public:
    using QDialog::QDialog;
    std::function<void()> cancel;
    void reject() override { cancel(); }
};
}

QString MainWindow::exportDestinationError(const QString& path, bool queueing) const {
    const auto key = pathKey(path);
    if (usesSourcePath(d.data, key))
        return Ui::text("Elige un destino distinto del material original.");
    for (const auto& task : exportQueue) {
        if (usesSourcePath(*task.project, key))
            return Ui::text("Elige un destino distinto del material original.");
        if (pathKey(task.settings.path) == key)
            return Ui::text("Ya hay una exportación en cola con ese destino.");
    }
    if (queueing && QFileInfo::exists(path))
        return Ui::text("Para la cola, elige un nombre de archivo que todavía no exista.");
    return {};
}

void MainWindow::showExportQueue(QWidget* parent) {
    stop();
    QDialog dialog(parent);
    dialog.setWindowTitle(Ui::text("Cola de exportación"));
    dialog.setObjectName("exportQueue");
    dialog.resize(640, 320);
    QVBoxLayout layout(&dialog);
    QListWidget list;
    list.setObjectName("exportQueueItems");
    list.setAlternatingRowColors(true);
    list.setAccessibleName(Ui::text("Cola de exportación"));
    layout.addWidget(&list, 1);
    const auto emptyHint = Ui::text("Usa Añadir a la cola en el diálogo de exportación para preparar un trabajo.");
    QLabel empty(emptyHint);
    empty.setWordWrap(true);
    layout.addWidget(&empty);
    QDialogButtonBox buttons(QDialogButtonBox::Close);
    auto* remove = buttons.addButton(Ui::text("Quitar de la cola"), QDialogButtonBox::ActionRole);
    auto* run = buttons.addButton(Ui::text("Iniciar cola"), QDialogButtonBox::ActionRole);
    remove->setObjectName("removeExportTask");
    run->setObjectName("startExportQueue");
    layout.addWidget(&buttons);

    const auto refresh = [&] {
        const int row = list.currentRow();
        list.clear();
        for (const auto& task : exportQueue) {
            const auto& s = task.settings;
            const auto name = QFileInfo(s.path).fileName();
            const auto format = s.stillImage ? QString("PNG") : QString("%1 fps · MP4").arg(s.fps.value());
            const auto framing = task.project->fillFrame ? Ui::text("Rellenar") : Ui::text("Ajustar");
            auto range = formatTimecode(s.start, task.project->fps);
            if (!s.stillImage) range += " – " + formatTimecode(s.end, task.project->fps);
            auto* item = new QListWidgetItem(QString("%1\n%2 × %3 · %4 · %5 · %6")
                .arg(name).arg(s.width).arg(s.height).arg(format, framing, range), &list);
            item->setToolTip(s.path);
        }
        if (list.count()) list.setCurrentRow(std::clamp(row, 0, list.count() - 1));
        empty.setText(emptyHint);
        empty.setVisible(exportQueue.isEmpty());
        run->setEnabled(!exportQueue.isEmpty());
        remove->setEnabled(list.currentRow() >= 0);
    };
    connect(&list, &QListWidget::currentRowChanged, &dialog, [=](int row) { remove->setEnabled(row >= 0); });
    connect(remove, &QPushButton::clicked, &dialog, [&] {
        if (list.currentRow() >= 0) exportQueue.removeAt(list.currentRow());
        refresh();
    });
    connect(run, &QPushButton::clicked, &dialog, [&] {
        QStringList failures;
        const int total = exportQueue.size();
        int completed = 0;
        bool canceled = false;
        for (int position = 1, row = 0; position <= total; ++position) {
            list.setCurrentRow(row);
            const auto result = runExport(exportQueue.at(row), &dialog, position, total);
            if (result.canceled) {
                canceled = true;
                break;
            }
            if (!result.error.isEmpty()) {
                failures << exportQueue.at(row).settings.path + "\n" + result.error;
                ++row;
            } else {
                ++completed;
                exportQueue.removeAt(row);
                refresh();
            }
        }
        const auto summary = QString(Ui::text("Exportaciones completadas: %1 de %2")).arg(completed).arg(total);
        if (!failures.isEmpty()) {
            QMessageBox report(QMessageBox::Warning, dialog.windowTitle(), summary, QMessageBox::Ok, &dialog);
            report.setInformativeText(Ui::text("Los trabajos pendientes siguen en la cola."));
            report.setDetailedText(failures.join("\n\n"));
            report.exec();
        } else if (canceled) {
            empty.setText(summary + "\n" + Ui::text("Los trabajos pendientes siguen en la cola."));
            empty.show();
        } else {
            QMessageBox::information(&dialog, dialog.windowTitle(), summary);
        }
    });
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    refresh();
    dialog.exec();
}

MainWindow::ExportResult MainWindow::runExport(const ExportTask& task, QWidget* parent,
                                               int queueIndex, int queueSize) {
    auto settings = task.settings;
    const QString destination = settings.path;
    const bool queued = queueSize > 0;
    const bool still = settings.stillImage;
    const auto key = pathKey(destination);
    if (usesSourcePath(d.data, key) || usesSourcePath(*task.project, key))
        return {Ui::text("Elige un destino distinto del material original.")};
    if (queued && QFileInfo::exists(destination))
        return {Ui::text("Para la cola, elige un nombre de archivo que todavía no exista.")};
    QTemporaryDir temp(QFileInfo(destination).absolutePath() + "/.nevada-XXXXXX");
    if (!temp.isValid()) return {temp.errorString()};
    settings.path = temp.filePath(still ? "cover.png" : "render.mp4");
    Renderer job(task.project, settings);
    ExportProgress progress(parent);
    progress.setObjectName("exportProgress");
    progress.setWindowTitle(still ? Ui::text("Exportando portada") : Ui::text("Renderizando vídeo"));
    progress.setMinimumWidth(500);
    QVBoxLayout layout(&progress);
    QLabel taskLabel, phase, position, composition, times, usageLabel(Ui::text("Midiendo CPU y GPU de Nevada…"));
    taskLabel.setTextFormat(Qt::PlainText);
    taskLabel.setWordWrap(true);
    if (queued) {
        taskLabel.setText(QString(Ui::text("%1 de %2 · %3")).arg(queueIndex).arg(queueSize)
            .arg(QFileInfo(destination).fileName()));
        layout.addWidget(&taskLabel);
    }
    phase.setText(still ? Ui::text("Preparando portada…") : Ui::text("Preparando vídeo…"));
    QProgressBar bar;
    bar.setRange(0, still ? 0 : 100);
    bar.setValue(0);
    QDialogButtonBox controls(QDialogButtonBox::Cancel);
    for (auto* widget : std::initializer_list<QWidget*>{&phase, &bar, &position, &composition, &times, &usageLabel, &controls})
        layout.addWidget(widget);
    QElapsedTimer elapsed;
    RenderUsage usage;
    QTimer telemetry;
    ExportResult result;
    bool finishing = false;
    int processed = 0, totalFrames = 0;
    double rate = 0;
    const auto duration = [](qint64 seconds) {
        return QString("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
            .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
    };
    const auto updateTimes = [&] {
        const qint64 seconds = elapsed.elapsed() / 1000;
        QString remaining = Ui::text("calculando…");
        if (finishing) remaining = Ui::text("finalizando MP4…");
        else if (seconds >= 2 && rate > 0 && processed < totalFrames)
            remaining = "≈ " + duration(qint64(std::ceil((totalFrames - processed) / rate)));
        times.setText(Ui::text("Transcurrido ") + duration(seconds) +
            (still ? QString() : Ui::text("   ·   Restante ") + remaining));
    };
    progress.cancel = [&] {
        result.canceled = true;
        controls.setEnabled(false);
        phase.setText(Ui::text("Cancelando exportación…"));
        job.cancel();
    };
    connect(&controls, &QDialogButtonBox::rejected, &progress, &QDialog::reject);
    connect(&telemetry, &QTimer::timeout, &progress, [&] {
        updateTimes();
        usageLabel.setText(usage.sample());
    });
    connect(&job, &Renderer::progress, &progress,
        [&](int n, int total, double fps, qint64 timelineTime, int layers, bool cpuComposition) {
            if (result.canceled) return;
            processed = n;
            totalFrames = total;
            rate = fps;
            phase.setText(QString(Ui::text("%1   ·   %2 / %3   ·   %4 fotogramas/s"))
                .arg(settings.encoder).arg(n).arg(total).arg(fps, 0, 'f', 1));
            position.setText(Ui::text("Línea de tiempo   ") + formatTimecode(timelineTime, task.project->fps)
                + (queued ? QString() : Ui::text("   ·   Marcador naranja")));
            if (layers > 1) composition.setText(QString(Ui::text("Solape   ·   %1 capas visibles")).arg(layers));
            else if (layers == 1) composition.setText(Ui::text("1 capa de vídeo visible"));
            else composition.setText(Ui::text("Sin vídeo visible"));
            if (cpuComposition) composition.setText(composition.text() + Ui::text("   ·   Composición en CPU"));
            if (!queued) timeline->setRenderPosition(timelineTime);
            bar.setValue(std::min(99, int(100.0 * n / total)));
            updateTimes();
        });
    connect(&job, &Renderer::finalizing, &progress, [&] {
        if (result.canceled) return;
        finishing = true;
        phase.setText(Ui::text("Escribiendo los últimos datos del MP4…"));
        position.clear();
        composition.clear();
        if (!queued) timeline->setRenderPosition(std::nullopt);
        updateTimes();
    });
    connect(&job, &Renderer::done, &progress, [&](bool success, const QString& message) {
        if (!success) result.error = message;
        progress.accept();
    });
    elapsed.start();
    updateTimes();
    telemetry.start(1000);
    QTimer::singleShot(0, &progress, [&] { job.start(); });
    progress.exec();
    job.wait();
    if (!queued) timeline->setRenderPosition(std::nullopt);
    if (result.canceled || !result.error.isEmpty()) return result;
    const auto from = QDir::toNativeSeparators(settings.path);
    const auto to = QDir::toNativeSeparators(destination);
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (queued ? 0 : MOVEFILE_REPLACE_EXISTING);
    if (!MoveFileExW(reinterpret_cast<LPCWSTR>(from.utf16()), reinterpret_cast<LPCWSTR>(to.utf16()), flags)) {
        temp.setAutoRemove(false);
        return {Ui::text("No se pudo mover el archivo exportado.") + "\n" +
            Ui::text("Archivo guardado en ") + settings.path};
    }
    return result;
}

bool MainWindow::verifyExportQueue() {
    MainWindow editor(false);
    auto media = d.data.media.front();
    media.id = editor.d.data.newId();
    editor.d.data.media.push_back(media);
    editor.d.addMediaToTimeline(media.id, 0, editor.d.selectedTrackId);
    const auto frame = [&](int n) { return frameToTime(n, editor.d.data.fps); };
    const auto enqueue = [&](int preset, bool fill, bool region, const QString& name) {
        QTimer driver;
        connect(&driver, &QTimer::timeout, &editor, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "exportSettings") return;
            dialog->findChild<QComboBox*>("renderPreset")->setCurrentIndex(preset);
            dialog->findChild<QComboBox*>("renderFit")->setCurrentIndex(fill);
            dialog->findChild<QCheckBox*>("renderTimeSelection")->setChecked(region);
            auto* encoder = dialog->findChild<QComboBox*>("renderEncoder");
            const int cpu = encoder->findData("libopenh264");
            if (cpu >= 0) encoder->setCurrentIndex(cpu);
            QTimer::singleShot(0, dialog, [&] {
                if (auto* chooser = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                    chooser->selectFile(QDir::current().filePath(name));
                    static_cast<QDialog*>(chooser)->accept();
                }
            });
            driver.stop();
            QTimer watchdog;
            connect(&watchdog, &QTimer::timeout, dialog, [dialog] {
                if (auto* modal = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
                    if (modal != dialog) modal->reject();
            });
            watchdog.start(4000);
            dialog->findChild<QPushButton*>("enqueueExport")->click();
            dialog->reject();
        });
        const int before = editor.exportQueue.size();
        driver.start(25);
        editor.render();
        return editor.exportQueue.size() == before + 1;
    };
    editor.d.setLoop(0, frame(12));
    if (!enqueue(0, false, true, "queue-4k.mp4")) return false;
    editor.d.setLoop(frame(12), frame(30));
    if (!enqueue(4, true, true, "queue-short.mp4")) return false;
    editor.d.setCursor(frame(40));
    if (!enqueue(int(outputPresets().size()) - 1, false, false, "queue-cover.png")) return false;
    const auto& jobs = editor.exportQueue;
    if (jobs[0].settings.end != frame(12) || jobs[0].project->fillFrame ||
        jobs[1].settings.start != frame(12) || jobs[1].settings.end != frame(30) || !jobs[1].project->fillFrame ||
        jobs[2].settings.start != frame(40) || !jobs[2].settings.stillImage ||
        editor.exportDestinationError(jobs[2].settings.path, true).isEmpty()) return false;

    editor.d.resetNew(); // The queue must export the saved snapshots even from another project.
    editor.d.commit();
    auto* action = editor.findChild<QAction*>("openExportQueue");
    if (!action) return false;
    const auto runQueue = [&](bool cancel) {
        QTimer driver;
        bool started = false, canceled = false;
        connect(&driver, &QTimer::timeout, &editor, [&] {
            auto* modal = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!modal) return;
            if (auto* result = qobject_cast<QMessageBox*>(modal)) {
                result->accept();
            } else if (modal->objectName() == "exportProgress" && cancel && !canceled) {
                canceled = true;
                modal->reject();
            } else if (modal->objectName() == "exportQueue" && !started) {
                started = true;
                modal->grab().save("export-queue.png");
                QTimer::singleShot(0, modal, [&, modal] {
                    if (cancel) {
                        QTimer::singleShot(0, modal, [&] {
                            auto* progress = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                            if (progress && progress->objectName() == "exportProgress") {
                                canceled = true;
                                progress->reject();
                            }
                        });
                    }
                    modal->findChild<QPushButton*>("startExportQueue")->click();
                    modal->reject();
                });
            }
        });
        driver.start(25);
        action->trigger();
        return started && (!cancel || canceled);
    };
    if (!runQueue(true) || jobs.size() != 3 || QFile::exists("queue-4k.mp4")) return false;
    if (!runQueue(false) || !jobs.isEmpty() || !QFile::exists("queue-4k.mp4") || !QFile::exists("queue-short.mp4"))
        return false;
    return QImage("queue-cover.png").size() == QSize(3000, 3000);
}
