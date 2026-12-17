#include "translate.h"
#include "constants.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QVariant>

namespace {
using Dictionary = QHash<QString, QString>;

struct Catalogs {
    QHash<QString, Dictionary> languages;
    QHash<const QChar *, QByteArray> sourceKeys;
    QHash<QString, QByteArray> valueKeys;

    Catalogs()
    {
        QDir dir(QStringLiteral(":/modern/i18n"));
        Dictionary english;
        for (const auto &fileName : dir.entryList({QStringLiteral("*.json")}, QDir::Files)) {
            QFile file(dir.filePath(fileName));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const auto entries = QJsonDocument::fromJson(file.readAll()).object();
            Dictionary words;
            for (auto it = entries.begin(); it != entries.end(); ++it) {
                const auto value = it.value().toString();
                if (!value.isEmpty())
                    words.insert(it.key(), value);
                english.insert(it.key(), it.key());
            }
            languages.insert(QFileInfo(fileName).completeBaseName(), words);
        }
        languages.insert(QStringLiteral("en_US"), english);
        // Qt shares QString storage when returning translations and widget properties.
        // Keep each buffer alive. Equal user text from another source has a different buffer.
        for (auto dict = languages.cbegin(); dict != languages.cend(); ++dict) {
            const auto &words = dict.value();
            for (auto it = words.cbegin(); it != words.cend(); ++it) {
                const QByteArray utf8Key = it.key().toUtf8();
                sourceKeys.insert(it.value().constData(), utf8Key);
                valueKeys.insert(it.value(), utf8Key);
            }
        }
    }
};

const Catalogs &catalogs()
{
    static const Catalogs catalogs;
    return catalogs;
}

class ModernTranslator final : public QTranslator {
public:
    explicit ModernTranslator(const QString &language)
        : words(catalogs().languages.value(language)), english(catalogs().languages.value("en_US")) {}

    bool isEmpty() const override { return english.isEmpty(); }

    QString translate(const char *context, const char *source, const char *comment, int n) const override
    {
        if (!source || qstrcmp(context, "QObject") || comment || n >= 0)
            return {};
        const auto key = QString::fromUtf8(source);
        const auto it = words.constFind(key);
        return it == words.constEnd() ? english.value(key) : it.value();
    }

private:
    const Dictionary words;
    const Dictionary english;
};

void updateProperty(QWidget *widget, const char *property)
{
    const QString old = widget->property(property).toString();
    const bool isText = qstrcmp(property, "text") == 0;

    QByteArray sourceKey;
    if (isText)
        sourceKey = widget->property(modern::prop::sourceKey).toByteArray();

    if (sourceKey.isEmpty() && !old.isEmpty()) {
        const auto &keys = catalogs().sourceKeys;
        const auto it = keys.constFind(old.constData());
        if (it != keys.constEnd()) {
            sourceKey = it.value();
        } else {
            const auto &valKeys = catalogs().valueKeys;
            const auto vit = valKeys.constFind(old);
            if (vit != valKeys.constEnd())
                sourceKey = vit.value();
        }
    }

    if (sourceKey.isEmpty())
        return;

    if (isText && widget->property(modern::prop::sourceKey).toByteArray() != sourceKey)
        widget->setProperty(modern::prop::sourceKey, sourceKey);

    const QString translated = QObject::tr(sourceKey.constData());
    if (old == translated)
        return;

    auto *button = qobject_cast<QAbstractButton *>(widget);
    if (button && isText) {
        const auto shortcut = button->shortcut();
        button->setText(translated);
        if (!shortcut.isEmpty() && shortcut != QKeySequence::mnemonic(old))
            button->setShortcut(shortcut);
    } else {
        widget->setProperty(property, translated);
    }
}
}

QTranslator *modern::translatorFor(const QString &language)
{
    return new ModernTranslator(language);
}

void modern::retranslateTexts(QWidget *window)
{
    if (!window)
        return;

    for (auto *widget : window->findChildren<QWidget *>()) {
        if (widget->property("modern") == QStringLiteral("nav"))
            continue;
        if (qobject_cast<QLabel *>(widget) || qobject_cast<QAbstractButton *>(widget))
            updateProperty(widget, "text");
        updateProperty(widget, "placeholderText");
        updateProperty(widget, "toolTip");
        updateProperty(widget, "accessibleName");
    }
}
