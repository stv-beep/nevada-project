#include "ui/ClipColorEditor.h"
#include "engine/Compositor.h"
#include "ui/Language.h"
#include <QtWidgets>
#include <algorithm>

void editClipColor(QWidget* parent, Document& doc, int id, const QString& proxy, Time at) {
    const auto* event = doc.findEvent(id);
    if (!event || event->length <= 0) return;
    const Event clip = *event;
    const auto* media = doc.data.findMedia(clip.mediaId);
    if (!media || !media->hasVideo) return;
    const auto fps = doc.data.fps;
    const bool fill = doc.data.fillFrame;
    const QSize canvas = QSize(doc.data.width, doc.data.height).scaled(640, 360, Qt::KeepAspectRatio);
    const QRect decode = fitRect(media->width, media->height, 960, 540);
    ClipColor color = clip.color;

    QDialog dialog(parent);
    const auto title = Ui::text("Corrección de color");
    dialog.setWindowTitle(title + "  ·  " + media->fileName());
    auto layout = new QVBoxLayout(&dialog);
    auto body = new QHBoxLayout;
    layout->addLayout(body);
    auto view = new QLabel;
    view->setObjectName("clipColorPreview");
    view->setObjectName("clipColorPreview");
    view->setFixedSize(canvas);
    view->setAlignment(Qt::AlignCenter);
    body->addWidget(view);
    auto controls = new QFormLayout;
    body->addLayout(controls);
    auto compare = new QCheckBox(Ui::text("Mostrar original"));
    auto reset = new QPushButton(Ui::text("Restablecer todo"));
    reset->setAutoDefault(false);
    auto position = new QSlider(Qt::Horizontal);
    auto timecode = new QLabel;
    auto transport = new QHBoxLayout;
    layout->addLayout(transport);
    transport->addWidget(timecode);
    transport->addWidget(position, 1);
    position->setRange(0, int(std::max<Time>(0, timeToFrame(clip.length - 1, fps))));
    position->setValue(int(std::clamp<Time>(timeToFrame(at - clip.start, fps), 0, position->maximum())));
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(Ui::text("Aplicar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(Ui::text("Cancelar"));
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    VideoDecoder decoder;
    QImage original;
    if (media->isImage) {
        QImageReader reader(media->path);
        reader.setScaledSize(decode.size());
        original = reader.read();
    } else if (proxy.isEmpty() || !decoder.open(proxy, true)) {
        decoder.open(media->path, true);
    }
    auto sourceTime = [&] { return clip.offset + frameToTime(position->value(), fps); };
    auto refresh = [&] {
        reset->setEnabled(!color.isNeutral());
        if (original.isNull()) {
            view->setText(Ui::text("Fotograma no disponible"));
            return;
        }
        QImage image = original;
        if (!compare->isChecked()) applyClipColor(image, color);
        QImage preview(canvas, QImage::Format_ARGB32_Premultiplied);
        preview.fill(Qt::black);
        QPainter painter(&preview);
        const auto framing = clip.framingAt(snapToFrame(sourceTime(), fps));
        drawFramed(painter, image, canvas, fitRect(media->width, media->height, canvas.width(), canvas.height(), fill,
                                                  framing.values[Framing::Rotation]), framing);
        painter.end();
        view->setPixmap(QPixmap::fromImage(preview));
    };

    struct Control {
        const char* label;
        int ClipColor::*value;
        int maximum;
        double step;
    };
    const Control fields[] = {
        {"Exposición", &ClipColor::exposure, 200, 0.01},
        {"Contraste", &ClipColor::contrast, 100, 1},
        {"Saturación", &ClipColor::saturation, 100, 1},
        {"Temperatura", &ClipColor::temperature, 100, 1},
    };
    for (const auto& field : fields) {
        auto slider = new QSlider(Qt::Horizontal);
        slider->setMinimumWidth(120);
        slider->setRange(-field.maximum, field.maximum);
        slider->setValue(color.*field.value);
        auto number = new QDoubleSpinBox;
        number->setDecimals(field.step < 1 ? 2 : 0);
        number->setSingleStep(field.step < 1 ? 0.1 : 1);
        number->setRange(-field.maximum * field.step, field.maximum * field.step);
        number->setValue(slider->value() * field.step);
        number->setSuffix(field.step < 1 ? " EV" : " %");
        number->setKeyboardTracking(false);
        auto row = new QHBoxLayout;
        row->addWidget(slider, 1);
        row->addWidget(number);
        controls->addRow(Ui::text(field.label), row);
        QObject::connect(slider, &QSlider::valueChanged, &dialog, [&, number, field](int value) {
            QSignalBlocker block(number);
            number->setValue(value * field.step);
            color.*field.value = value;
            refresh();
        });
        QObject::connect(number, qOverload<double>(&QDoubleSpinBox::valueChanged), &dialog,
                         [slider, field](double value) { slider->setValue(qRound(value / field.step)); });
        QObject::connect(reset, &QPushButton::clicked, slider, [slider] { slider->setValue(0); });
    }
    controls->addRow(compare);
    controls->addRow(reset);
    QObject::connect(compare, &QCheckBox::toggled, &dialog, refresh);
    QTimer seek;
    seek.setSingleShot(true);
    auto load = [&] {
        if (decoder.isOpen()) original = decoder.frameAt(sourceTime(), decode.width(), decode.height());
        refresh();
    };
    auto updatePosition = [&] { timecode->setText(formatTimecode(frameToTime(position->value(), fps), fps)); };
    QObject::connect(&seek, &QTimer::timeout, &dialog, load);
    QObject::connect(position, &QSlider::valueChanged, &dialog, [&] {
        updatePosition();
        seek.start(35);
    });
    updatePosition();
    load();

    if (dialog.exec() != QDialog::Accepted) return;
    auto* edited = doc.findEvent(id);
    if (!edited || edited->color == color) return;
    doc.checkpoint(title);
    edited->color = color;
    doc.commit();
}
