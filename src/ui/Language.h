#pragma once

#include <QString>

class QApplication;

namespace Ui {
enum class Language { Spanish, English };

void initializeLanguage(QApplication& app);
Language activeLanguage();
Language preferredLanguage();
bool saveLanguage(Language language);
QString text(const QString& spanish);
QString text(const char* spanish);
}
