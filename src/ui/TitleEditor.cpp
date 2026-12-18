#include "TitleEditor.h"
#include "ui/Language.h"
#include "engine/Compositor.h"
#include <QtWidgets>
#include <algorithm>

namespace {
class TitleCanvas : public QWidget {
public:
    QImage background;
    TitleStyle style;
    std::function<void(QPointF)> moveAnchor;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(),Qt::black);
        painter.drawImage(rect(),background);
        const auto title=makeTitleGraphic(style,size());
        painter.drawImage(title.origin,title.image);
    }

    void mousePressEvent(QMouseEvent* event) override {
        if(event->button()==Qt::LeftButton) position(event->localPos());
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if(event->buttons()&Qt::LeftButton) position(event->localPos());
    }

private:
    void position(QPointF point) {
        moveAnchor({std::clamp(point.x()*100./width(),0.,100.),
                    std::clamp(point.y()*100./height(),0.,100.)});
    }
};
}

bool editTitle(QWidget* parent, const ProjectData& project, Time at, int eventId, TitleStyle& style) {
    QDialog dialog(parent);
    dialog.setObjectName("titleEditor");
    dialog.setWindowTitle(eventId?Ui::text("Editar texto"):Ui::text("Añadir texto"));
    QVBoxLayout layout(&dialog);
    QHBoxLayout columns;
    layout.addLayout(&columns);

    TitleCanvas canvas;
    canvas.setFixedSize(QSize(project.width,project.height).scaled(540,340,Qt::KeepAspectRatio).expandedTo({1,1}));
    canvas.setCursor(Qt::CrossCursor);
    canvas.setToolTip(Ui::text("Arrastra para colocar el texto."));
    columns.addWidget(&canvas,0,Qt::AlignTop|Qt::AlignHCenter);
    ProjectData background=project;
    if(eventId){
        for(auto& track:background.tracks){
            auto& events=track.events;
            events.erase(std::remove_if(events.begin(),events.end(),[eventId](const Event& e){
                return e.id==eventId;
            }),events.end());
        }
    }
    Compositor compositor(true);
    canvas.background=compositor.compose(background,at,canvas.width(),canvas.height());

    QFormLayout form;
    columns.addLayout(&form,1);
    QPlainTextEdit text;
    text.setObjectName("titleText");
    text.setPlainText(style.text);
    text.setFixedHeight(86);
    form.addRow(Ui::text("Texto"),&text);
    QFontComboBox family;
    family.setCurrentFont(QFont(style.family));
    form.addRow(Ui::text("Fuente"),&family);
    QCheckBox bold(Ui::text("Negrita")), italic(Ui::text("Cursiva")), shadow(Ui::text("Mostrar sombra"));
    bold.setChecked(style.bold);
    italic.setChecked(style.italic);
    shadow.setChecked(style.shadow);
    QHBoxLayout fontStyle;
    fontStyle.addWidget(&bold);
    fontStyle.addWidget(&italic);
    form.addRow(&fontStyle);
    QDoubleSpinBox size, x, y, outline;
    auto addValue=[&](QString label,QDoubleSpinBox& field,double low,double high,double value){
        field.setRange(low,high);
        field.setDecimals(1);
        field.setSuffix(" %");
        field.setValue(value);
        form.addRow(label,&field);
    };
    addValue(Ui::text("Tamaño"),size,1,40,style.size);
    size.setToolTip(Ui::text("Porcentaje del lado más corto del cuadro."));
    addValue(Ui::text("Posición X"),x,0,100,style.x);
    addValue(Ui::text("Posición Y"),y,0,100,style.y);
    addValue(Ui::text("Grosor del contorno"),outline,0,25,style.outline);
    form.addRow(Ui::text("Sombra"),&shadow);
    QColor fill=style.color, stroke=style.outlineColor;
    QPushButton fillButton, strokeButton;
    fillButton.setAutoDefault(false);
    strokeButton.setAutoDefault(false);
    form.addRow(Ui::text("Color del texto"),&fillButton);
    form.addRow(Ui::text("Color del contorno"),&strokeButton);

    QLabel hint(Ui::text("Arrastra sobre la imagen para colocar el texto."));
    layout.addWidget(&hint);
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    auto apply=buttons.button(QDialogButtonBox::Save);
    apply->setText(Ui::text("Aplicar"));
    buttons.button(QDialogButtonBox::Cancel)->setText(Ui::text("Cancelar"));
    layout.addWidget(&buttons);
    auto refresh=[&]{
        canvas.style.text=text.toPlainText().left(2000);
        canvas.style.family=family.currentFont().family();
        canvas.style.size=size.value();
        canvas.style.x=x.value();
        canvas.style.y=y.value();
        canvas.style.color=fill;
        canvas.style.outline=outline.value();
        canvas.style.outlineColor=stroke;
        canvas.style.bold=bold.isChecked();
        canvas.style.italic=italic.isChecked();
        canvas.style.shadow=shadow.isChecked();
        fillButton.setText(fill.name().toUpper());
        strokeButton.setText(stroke.name().toUpper());
        apply->setEnabled(!canvas.style.text.trimmed().isEmpty());
        canvas.update();
    };
    auto pickColor=[&](QPushButton& button,QColor& color,const QString& label){
        auto* selectedColor=&color;
        QObject::connect(&button,&QPushButton::clicked,&dialog,[&,selectedColor,label]{
            auto chosen=QColorDialog::getColor(*selectedColor,&dialog,label);
            if(chosen.isValid()){
                *selectedColor=chosen;
                refresh();
            }
        });
    };
    pickColor(fillButton,fill,Ui::text("Color del texto"));
    pickColor(strokeButton,stroke,Ui::text("Color del contorno"));
    QObject::connect(&text,&QPlainTextEdit::textChanged,&dialog,refresh);
    QObject::connect(&family,&QFontComboBox::currentFontChanged,&dialog,refresh);
    for(auto field:{&size,&x,&y,&outline})
        QObject::connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),&dialog,refresh);
    for(auto toggle:{&bold,&italic,&shadow})
        QObject::connect(toggle,&QCheckBox::toggled,&dialog,refresh);
    canvas.moveAnchor=[&](QPointF anchor){
        const QSignalBlocker blockX(x),blockY(y);
        x.setValue(anchor.x());
        y.setValue(anchor.y());
        refresh();
    };
    QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    refresh();
    text.setFocus();
    text.selectAll();
    if(dialog.exec()!=QDialog::Accepted || canvas.style.text.trimmed().isEmpty()) return false;
    style=canvas.style;
    return true;
}
