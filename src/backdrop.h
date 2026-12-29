#pragma once

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

class BackdropProvider : public QQuickImageProvider {
public:
    BackdropProvider();
    void setImage(const QImage &image);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QImage m_image;
};

class Backdrop : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(int width READ width NOTIFY changed)
    Q_PROPERTY(int height READ height NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit Backdrop(BackdropProvider *provider, QObject *parent = nullptr);

    bool active() const { return m_active; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    int revision() const { return m_revision; }

    Q_INVOKABLE bool capture();

signals:
    void changed();

private:
    BackdropProvider *m_provider;
    bool m_active = false;
    int m_width = 0;
    int m_height = 0;
    int m_revision = 0;
};
