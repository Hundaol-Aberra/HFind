#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
// Each sparse index key is the first word in a compressed block.
QJsonValue wiktionary(const QString &word) {
    static const QDir dir = [] {
        const QDir bin(QCoreApplication::applicationDirPath());
        return QDir(bin.filePath(bin.exists("wiktionary/index.json")
            ? "wiktionary" : "../share/glassfind/wiktionary"));
    }();
    static const auto index = [] {
        QMap<QString, QPair<qint64, int>> ranges;
        QFile file(dir.filePath("index.json"));
        if (!file.open(QIODevice::ReadOnly)) return ranges;
        for (auto value : QJsonDocument::fromJson(file.readAll()).array()) {
            const auto range = value.toArray();
            ranges.insert(range.at(0).toString(), {range.at(1).toInteger(), range.at(2).toInt()});
        }
        return ranges;
    }();
    auto it = index.upperBound(word);
    if (it == index.cbegin()) return {};
    --it;
    QFile file(dir.filePath("english.bin"));
    if (!file.open(QIODevice::ReadOnly) || !file.seek(it->first)) return {};
    return QJsonDocument::fromJson(qUncompress(file.read(it->second))).object().value(word);
}

QJsonObject dictionaryBlock(const QString &word) {
    static const auto index = [] {
        QFile file(":/wordnet/index.json");
        if (!file.open(QIODevice::ReadOnly)) return QJsonObject{};
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    const auto range = index.value(word.left(2)).toArray();
    if (range.size() != 2) return {};
    QFile file(":/wordnet/english.bin");
    if (!file.open(QIODevice::ReadOnly) || !file.seek(range[0].toInt())) return {};
    return QJsonDocument::fromJson(qUncompress(file.read(range[1].toInt()))).object();
}
}

void Backend::define() {
    headword = terms.simplified().toLower().replace(QChar(0x2019), QChar(39));
    auto detailed = wiktionary(headword);
    if (detailed.isString()) {
        const QString base = detailed.toString();
        detailed = wiktionary(base);
        if (detailed.isArray()) headword = base;
    }
    for (const auto &value : detailed.toArray()) {
        const auto sense = value.toArray();
        if (sense.size() != 8 || sense[1].toString().isEmpty()) continue;
        rows << sense[1].toString();
        meanings << QVariantMap{{"part", sense[0].toString()}, {"example", sense[2].toString()},
                                {"synonyms", sense[3].toString()}, {"antonyms", sense[4].toString()},
                                {"usage", sense[5].toString()}, {"ipa", sense[6].toString()},
                                {"origin", sense[7].toString()}, {"source", "Wiktionary"}};
    }
    if (!rows.isEmpty()) return;
    const QString prefix = headword.left(2);
    if (dictionaryPrefix != prefix) {
        dictionaryPrefix = prefix;
        dictionary = dictionaryBlock(headword);
    }
    // WordNet includes irregular forms. Try common regular endings as well.
    QStringList candidates{headword};
    for (const auto &ending : {QStringLiteral("s"), QStringLiteral("es"), QStringLiteral("ied"),
                               QStringLiteral("ies"), QStringLiteral("ing"), QStringLiteral("ed")}) {
        if (!headword.endsWith(ending) || headword.size() <= ending.size()+1) continue;
        const QString stem = headword.chopped(ending.size());
        if (ending == "ies" || ending == "ied") candidates << stem + "y";
        else if (ending == "ing" || ending == "ed") {
            candidates << stem << stem + "e";
            if (stem.back() == stem.at(stem.size()-2)) candidates << stem.chopped(1);
        } else candidates << stem;
    }
    for (const auto &word : candidates) {
        auto entry = dictionary.value(word);
        if (entry.isUndefined()) continue;
        headword = word;
        if (entry.isString()) {
            headword = entry.toString();
            entry = (headword.left(2) == prefix ? dictionary : dictionaryBlock(headword)).value(headword);
        }
        for (const auto &value : entry.toArray()) {
            const auto sense = value.toArray();
            rows << sense.at(1).toString();
            meanings << QVariantMap{{"part", sense.at(0).toString()}, {"example", sense.at(2).toString()},
                                    {"synonyms", sense.at(3).toString()}};
        }
        if (!rows.isEmpty()) return;
    }
    status = "undefined";
}
