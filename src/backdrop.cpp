#include "backdrop.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>
#include <cmath>

namespace {

struct MonitorInfo {
    QString name;
    int width = 0;
    int height = 0;
};

MonitorInfo focusedHyprlandMonitor() {
    MonitorInfo info;
    if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
        return info;
    const QString hyprctl = QStandardPaths::findExecutable("hyprctl");
    if (hyprctl.isEmpty())
        return info;

    QProcess proc;
    proc.start(hyprctl, {"monitors", "-j"});
    if (!proc.waitForFinished(500) || proc.exitCode() != 0)
        return info;

    const QJsonArray monitors = QJsonDocument::fromJson(proc.readAllStandardOutput()).array();
    QJsonObject chosen;
    for (const QJsonValue &val : monitors) {
        const QJsonObject obj = val.toObject();
        if (obj.value("disabled").toBool())
            continue;
        if (chosen.isEmpty() || obj.value("focused").toBool()) {
            chosen = obj;
            if (obj.value("focused").toBool())
                break;
        }
    }
    if (chosen.isEmpty())
        return info;

    info.name = chosen.value("name").toString();
    const double scale = std::max(0.25, chosen.value("scale").toDouble(1.0));
    const int transform = chosen.value("transform").toInt(0);
    const bool rotated = (transform % 2) == 1;
    const double physW = chosen.value("width").toDouble(0);
    const double physH = chosen.value("height").toDouble(0);
    info.width = static_cast<int>(std::lround((rotated ? physH : physW) / scale));
    info.height = static_cast<int>(std::lround((rotated ? physW : physH) / scale));
    return info;
}

} // namespace

BackdropProvider::BackdropProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

void BackdropProvider::setImage(const QImage &image) {
    m_image = image;
}

QImage BackdropProvider::requestImage(const QString &, QSize *size, const QSize &requestedSize) {
    QImage out = m_image;
    if (out.isNull()) {
        out = QImage(2, 2, QImage::Format_RGBA8888);
        out.fill(Qt::black);
    }
    if (size)
        *size = out.size();
    if (requestedSize.width() > 0 && requestedSize.height() > 0 && requestedSize != out.size())
        return out.scaled(requestedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return out;
}

Backdrop::Backdrop(BackdropProvider *provider, QObject *parent)
    : QObject(parent), m_provider(provider) {}

bool Backdrop::capture() {
    // Optional override for deterministic offscreen preview/verification.
    if (const QString previewFile = qEnvironmentVariable("HFIND_BACKDROP_FILE"); !previewFile.isEmpty()) {
        QImage image(previewFile);
        if (!image.isNull()) {
            m_provider->setImage(image.convertToFormat(QImage::Format_RGBA8888));
            m_width = image.width();
            m_height = image.height();
            m_active = true;
            ++m_revision;
            emit changed();
            return true;
        }
    }

    if (!QGuiApplication::platformName().startsWith("wayland"))
        return false;

    const QString grim = QStandardPaths::findExecutable("grim");
    if (grim.isEmpty())
        return false;

    const MonitorInfo mon = focusedHyprlandMonitor();
    QStringList args;
    if (!mon.name.isEmpty())
        args << "-o" << mon.name;
    args << "-t" << "ppm" << "-";

    QProcess proc;
    proc.start(grim, args);
    if (!proc.waitForFinished(2000) || proc.exitCode() != 0)
        return false;

    QImage image;
    if (!image.loadFromData(proc.readAllStandardOutput(), "PPM"))
        return false;

    m_provider->setImage(image.convertToFormat(QImage::Format_RGBA8888));
    if (mon.width > 0 && mon.height > 0) {
        m_width = mon.width;
        m_height = mon.height;
    } else if (QScreen *screen = QGuiApplication::primaryScreen()) {
        m_width = screen->geometry().width();
        m_height = screen->geometry().height();
    } else {
        m_width = image.width();
        m_height = image.height();
    }
    m_active = true;
    ++m_revision;
    emit changed();
    return true;
}
