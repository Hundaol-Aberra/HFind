#pragma once
#include <QObject>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <QTemporaryDir>
#include <QVariantMap>
#include <memory>
#include <QUrl>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString mode MEMBER mode NOTIFY changed)
    Q_PROPERTY(QStringList rows MEMBER rows NOTIFY changed)
    Q_PROPERTY(QString headword MEMBER headword NOTIFY changed)
    Q_PROPERTY(QVariantList meanings MEMBER meanings NOTIFY changed)
    Q_PROPERTY(QVariantList appResults MEMBER appResults NOTIFY changed)
    Q_PROPERTY(QString status MEMBER status NOTIFY changed)
    Q_PROPERTY(QStringList messages MEMBER messages NOTIFY chatChanged)
    Q_PROPERTY(bool thinking MEMBER thinking NOTIFY chatChanged)
    Q_PROPERTY(bool chatFailed MEMBER chatFailed NOTIFY chatChanged)
    Q_PROPERTY(QVariantMap attachments MEMBER attachments NOTIFY chatChanged)
    Q_PROPERTY(QVariantMap recents READ recentItems NOTIFY recentsChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QStringList uploads READ uploads NOTIFY uploadsChanged)
    Q_PROPERTY(QString chatId READ chatId NOTIFY chatChanged)
public:
    QVariantMap recentItems() const { return recents; }
    Q_INVOKABLE void flushRecent();
    Q_INVOKABLE bool removeRecent(const QString &query);
    QVariantList history() const { return chats; }
    QString chatId() const { return current; }
    QStringList uploads() const;
    Q_INVOKABLE void captureScreen(bool region);
    Q_INVOKABLE QUrl screenshot(int index) const;
    Q_INVOKABLE bool attach(QUrl url);
    Q_INVOKABLE void detach(int index);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void openChat(QString id);
    Q_INVOKABLE bool deleteChat(QString id);
    Q_INVOKABLE void copyReply(QString text);
    QVariantMap attachments;
    Q_INVOKABLE bool openDownload(const QString &path) const;
    Q_INVOKABLE QString download(int reply, int file);
    Q_INVOKABLE void clearChat();
    QStringList messages;
    bool thinking = false, chatFailed = false;
    explicit Backend(QString root = {}, QString downloads = {}, QString historyPath = {});
    Q_INVOKABLE void search(QString input, bool detectMath = true);
    Q_INVOKABLE void activate(int index, bool reveal = false);
    QString mode = "go", status;
    QStringList rows;
    QString headword;
    QVariantList meanings;
    QVariantList appResults;
signals:
    void filesOpened();
    void closeRequested();
    void changed();
    void chatChanged();
    void submitted();
    void historyChanged();
    void uploadsChanged();
    void historyError();
    void recentsChanged();
    void recentsError();
    void captureFinished(bool failed);
private:
    QVariantMap recents;
    QTimer recentTimer;
    void loadRecents();
    void remember(int index = -1);
    bool storeRecents(const QString &section, const QVariantList &items);
    void saveChat();
    QString chatDir, current;
    QVariantList chats;
    QStringList paths;
    QHash<QString, std::shared_ptr<QTemporaryDir>> screenshots;
    bool capturing = false;
    void grabScreen(const QString &geometry);
    void finishCapture(bool failed);
    QString downloadDir;
    QHash<int, std::shared_ptr<QTemporaryDir>> outputs;
    void define();
    QString dictionaryPrefix;
    QJsonObject dictionary;
    struct AppEntry {
        QString name;
        QString genericName;
        QString comment;
        QString icon;
        QString keywords;
        QString desktopPath;
    };
    QList<AppEntry> apps;
    bool appsLoaded = false;
    void loadApps();
    bool searchApps(const QString &query);
    void find();
    void ask();
    QProcess *agent = nullptr;
    QString home, terms;
    QTimer delay;
    void finishFileOpen(bool success);
    QProcess *fileOpener = nullptr;
    QProcess *worker = nullptr;
};
