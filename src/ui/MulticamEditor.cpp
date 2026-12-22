#include "ui/MulticamEditor.h"
#include "ui/Language.h"
#include "engine/Playback.h"
#include <QtWidgets>
#include <algorithm>
#include <limits>

void editMulticam(QWidget* parent, Document& document, const Document::MulticamSelection& selection,
                  ProjectSnapshot preview, bool hardwareDecode) {
    QDialog dialog(parent);
    dialog.setObjectName("multicamEditor");
    dialog.setWindowTitle(Ui::text("Edición multicámara"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(Ui::text("Pulsa 1, 2 o 3, o haz clic en una cámara para cortar. Espacio reproduce o pausa.")));
    auto* hint = new QLabel(Ui::text("Al aplicar, solo queda la cámara elegida en cada punto del tramo común. Se conserva la mezcla de audio."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    auto* angles = new QButtonGroup(&dialog);
    std::vector<ProjectSnapshot> views;
    const auto fps = preview->fps;
    const QSize fit = QSize(preview->width, preview->height).scaled(288, 180, Qt::KeepAspectRatio);
    const QSize tile(std::max(16, fit.width() & ~1), std::max(16, fit.height() & ~1));
    for (const int id : selection.events) {
        Track* track = nullptr;
        const auto* event = document.findEvent(id, &track);
        auto view = std::make_shared<ProjectData>(*preview);
        view->tracks = {*track};
        view->tracks.front().events = {*event};
        views.push_back(std::move(view));
        const int angle = int(views.size()) - 1;
        const auto* medium = preview->findMedia(event->mediaId);
        auto* button = new QToolButton;
        button->setObjectName(QString("multicamAngle%1").arg(angle + 1));
        const auto label = QString("%1 · %2").arg(angle + 1).arg(track->name);
        button->setText(button->fontMetrics().elidedText(label, Qt::ElideRight, std::max(tile.width(), 110)));
        button->setToolTip(label + "\n" + medium->fileName());
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setCheckable(true);
        button->setIconSize(tile);
        button->setMinimumSize(tile.width() + 16, tile.height() + 36);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        button->setStyleSheet("QToolButton:checked { border: 2px solid #6ca9fa; }");
        QPixmap blank(tile);
        blank.fill(Qt::black);
        button->setIcon(QIcon(blank));
        angles->addButton(button, angle);
        row->addWidget(button, 1);
    }

    PlaybackEngine player(nullptr, std::move(views));
    player.setProject(std::move(preview));
    player.setHardwareDecode(hardwareDecode);
    player.setPreviewSize(tile.width(), tile.height());

    const auto first = timeToFrame(selection.start, fps);
    const auto last = timeToFrame(selection.end - 1, fps);
    const Time finalFrame = frameToTime(last, fps);
    Time cursor = std::clamp(document.snap(document.cursor), selection.start, finalFrame);
    if (document.cursor >= selection.end) cursor = selection.start;
    Document::MulticamCuts cuts{{selection.start, 0}};
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setObjectName("multicamPosition");
    slider->setAccessibleName(Ui::text("Posición en el tramo común"));
    slider->setRange(0, int(std::min<int64_t>(last - first, std::numeric_limits<int>::max())));
    layout->addWidget(slider);

    auto* transport = new QHBoxLayout;
    layout->addLayout(transport);
    auto* play = new QPushButton;
    play->setObjectName("multicamPlay");
    play->setAutoDefault(false);
    transport->addWidget(play);
    auto* time = new QLabel;
    transport->addWidget(time);
    transport->addStretch();
    auto* count = new QLabel;
    transport->addWidget(count);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* apply = buttons->addButton(Ui::text("Aplicar cortes"), QDialogButtonBox::AcceptRole);
    apply->setObjectName("multicamApply");
    apply->setAutoDefault(false);
    layout->addWidget(buttons);

    const auto refresh = [&] {
        const QSignalBlocker blocked(slider);
        slider->setValue(int(timeToFrame(cursor, fps) - first));
        time->setText(formatTimecode(cursor, fps));
        count->setText(QString(Ui::text("Cambios de cámara: %1")).arg(cuts.size() - 1));
        play->setText(player.isPlaying() ? Ui::text("Pausa") : Ui::text("Reproducir"));
        angles->button(std::prev(cuts.upper_bound(cursor))->second)->setChecked(true);
    };
    const auto position = [&] {
        return std::clamp(document.snap(player.position()), selection.start, finalFrame);
    };
    const auto pause = [&] {
        if (player.isPlaying()) {
            cursor = position();
            player.stop();
        }
        player.requestFrame(cursor);
        refresh();
    };
    const auto toggle = [&] {
        if (player.isPlaying()) {
            pause();
        } else {
            if (cursor >= finalFrame) cursor = selection.start;
            player.play(cursor, 1, false, 0, 0);
            refresh();
        }
    };
    const auto selectAngle = [&](int angle) {
        if (player.isPlaying()) cursor = position();
        auto current = std::prev(cuts.upper_bound(cursor));
        if (current->second != angle) {
            current = cuts.insert_or_assign(cursor, angle).first;
            auto next = std::next(current);
            if (next != cuts.end() && next->second == angle) cuts.erase(next);
            if (current != cuts.begin() && std::prev(current)->second == angle) cuts.erase(current);
        }
        refresh();
    };
    QObject::connect(angles, qOverload<int>(&QButtonGroup::idClicked), &dialog, selectAngle);
    for (int angle = 0; angle < int(selection.events.size()); ++angle) {
        auto* key = new QShortcut(QKeySequence(Qt::Key_1 + angle), &dialog);
        key->setAutoRepeat(false);
        QObject::connect(key, &QShortcut::activated, &dialog, [&, angle] { selectAngle(angle); });
    }
    auto* space = new QShortcut(QKeySequence(Qt::Key_Space), &dialog);
    space->setAutoRepeat(false);
    QObject::connect(space, &QShortcut::activated, &dialog, toggle);
    QObject::connect(play, &QPushButton::clicked, &dialog, toggle);
    QObject::connect(slider, &QSlider::valueChanged, &dialog, [&](int value) {
        player.stop();
        cursor = frameToTime(first + value, fps);
        player.requestFrame(cursor);
        refresh();
    });
    QObject::connect(&player, &PlaybackEngine::frameReady, &dialog, [&](const QImage& images, qint64 at) {
        if (at < selection.start || at >= selection.end) return;
        for (int angle = 0; angle < int(selection.events.size()); ++angle) {
            const auto image = images.copy(angle * tile.width(), 0, tile.width(), tile.height());
            angles->button(angle)->setIcon(QIcon(QPixmap::fromImage(image)));
        }
    });
    QTimer clock;
    QObject::connect(&clock, &QTimer::timeout, &dialog, [&] {
        if (!player.isPlaying()) return;
        if (player.position() >= selection.end) pause();
        else {
            cursor = position();
            refresh();
        }
    });
    clock.start(25);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    player.requestFrame(cursor);
    refresh();
    const int result = dialog.exec();
    pause();
    if (result == QDialog::Accepted && document.applyMulticamCuts(cuts))
        document.setCursor(cursor);
}
