#include "Language.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

namespace {
Ui::Language active=Ui::Language::Spanish;
QString settingsPath;
QJsonObject english;

// Qt Widgets uses these source strings for its standard buttons and text menus.
class SpanishWidgets : public QTranslator {
public:
    using QTranslator::QTranslator;
    bool isEmpty() const override { return false; }

    QString translate(const char* context,const char* source,const char*,int) const override {
        const QByteArray scope(context);
        const QByteArray key(source);
        if(scope=="QPlatformTheme" || scope=="QDialogButtonBox" || scope=="QMessageBox"){
            if(key=="Cancel") return "Cancelar";
            if(key=="Save") return "Guardar";
            if(key=="Discard") return "Descartar";
            if(key=="Close") return "Cerrar";
            if(key=="Apply") return "Aplicar";
            if(key=="Open") return "Abrir";
            if(key=="OK") return "Aceptar";
            if(key=="Yes" || key=="&Yes") return "&Sí";
            if(key=="No" || key=="&No") return "&No";
        }
        if(scope=="QColorDialog"){
            if(key=="Select Color") return "Seleccionar color";
            if(key=="Basic colors") return "Colores básicos";
            if(key=="Custom colors") return "Colores personalizados";
            if(key=="Add to Custom Colors") return "Añadir a colores personalizados";
            if(key=="Hu&e:") return "&Tono:";
            if(key=="&Sat:") return "&Saturación:";
            if(key=="&Val:") return "&Valor:";
            if(key=="&Red:") return "&Rojo:";
            if(key=="&Green:") return "&Verde:";
            if(key=="Bl&ue:") return "&Azul:";
            if(key=="A&lpha channel:") return "Canal &alfa:";
        }
        if(scope=="QLineEdit" || scope=="QWidgetTextControl"){
            if(key=="&Undo") return "&Deshacer";
            if(key=="&Redo") return "&Rehacer";
            if(key=="Cu&t") return "Cor&tar";
            if(key=="&Copy") return "&Copiar";
            if(key=="&Paste") return "&Pegar";
            if(key=="Delete") return "Eliminar";
            if(key=="Select All") return "Seleccionar todo";
        }
        return {};
    }
};
}

void Ui::initializeLanguage(QApplication& app) {
    const auto base=app.arguments().contains("--ui-test")?QDir::currentPath():app.applicationDirPath();
    settingsPath=QDir(base).filePath("data/settings.ini");
    active=preferredLanguage();
    if(active==Language::English){
        QFile catalog(":/language/en.json");
        if(catalog.open(QIODevice::ReadOnly))
            english=QJsonDocument::fromJson(catalog.readAll()).object();
    }else{
        app.installTranslator(new SpanishWidgets(&app));
    }
    QLocale::setDefault(QLocale(active==Language::English?QLocale::English:QLocale::Spanish));
}

Ui::Language Ui::activeLanguage() { return active; }

Ui::Language Ui::preferredLanguage() {
    QSettings settings(settingsPath,QSettings::IniFormat);
    return settings.value("interface/language")=="en"?Language::English:Language::Spanish;
}

bool Ui::saveLanguage(Language language) {
    QSettings settings(settingsPath,QSettings::IniFormat);
    settings.setValue("interface/language",language==Language::English?"en":"es");
    settings.sync();
    return settings.status()==QSettings::NoError;
}

QString Ui::text(const QString& spanish) {
    if(active!=Language::English) return spanish;
    return english.value(spanish).toString(spanish);
}

QString Ui::text(const char* spanish) { return text(QString::fromUtf8(spanish)); }
