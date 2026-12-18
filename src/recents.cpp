#include "backend.h"
#include <QDir>
#include <QJsonDocument>
#include <QSaveFile>

namespace {
const QStringList sections{"file", "calc", "dict"};
constexpr int limit = 100;
}

void Backend::loadRecents() {
    recentTimer.setSingleShot(true);
    recentTimer.setInterval(1200);
    connect(&recentTimer, &QTimer::timeout, this, [this] { remember(); });
    for (const auto &section : sections) {
        QFile file(QDir(chatDir).filePath("recents/" + section + ".json"));
        if (file.open(QFile::ReadOnly))
            recents.insert(section, QJsonDocument::fromJson(file.readAll()).toVariant().toList().mid(0, limit));
    }
}

bool Backend::storeRecents(const QString &section, const QVariantList &items) {
    if (!sections.contains(section)) return false;
    const QDir dir(QDir(chatDir).filePath("recents"));
    QSaveFile file(dir.filePath(section + ".json"));
    const auto data = QJsonDocument::fromVariant(items).toJson(QJsonDocument::Compact);
    if (!QDir().mkpath(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)
        || !file.open(QIODevice::WriteOnly)
        || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(data) != data.size() || !file.commit()) return false;
    recents.insert(section, items);
    emit recentsChanged();
    return true;
}

void Backend::remember(int index) {
    recentTimer.stop();
    if (!sections.contains(mode) || terms.isEmpty() || rows.isEmpty() || index >= rows.size()) return;
    auto items = recents.value(mode).toList();
    const auto match = mode == "file" ? Qt::CaseSensitive : Qt::CaseInsensitive;
    items.removeIf([&](const QVariant &item) {
        const auto entry = item.toMap();
        if (entry["query"].toString().compare(terms, match) != 0) return false;
        // A passive lookup should retain the previously selected file or sense.
        if (index < 0) index = rows.indexOf(entry["result"].toString());
        return true;
    });
    if (index < 0) index = 0;
    items.prepend(QVariantMap{{"query", terms}, {"result", rows[index]}});
    if (items.size() > limit) items.removeLast();
    if (items != recents.value(mode).toList() && !storeRecents(mode, items))
        emit recentsError();
}

void Backend::flushRecent() {
    if (recentTimer.isActive()) remember();
}

bool Backend::removeRecent(const QString &query) {
    auto items = recents.value(mode).toList();
    if (query.isEmpty()) items.clear();
    else items.removeIf([&](const QVariant &item) { return item.toMap()["query"] == query; });
    if (storeRecents(mode, items)) return true;
    emit recentsError();
    return false;
}
