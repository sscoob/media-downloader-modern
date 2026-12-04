#ifndef MODERN_TRANSLATE_H
#define MODERN_TRANSLATE_H

#include <QTranslator>

class QWidget;

namespace modern {
QTranslator *translatorFor(const QString &language);
void retranslateTexts(QWidget *window);
}

#endif
