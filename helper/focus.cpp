#include <QDebug>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSocketNotifier>
#include "data-control.h"
#include "selection.h"

struct Session {
    wl_seat *seat = nullptr;
    ext_data_control_manager_v1 *manager = nullptr;
    SelectionState state;
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Session session;
    auto display = wl_display_connect(nullptr);
    if (!display) return 1;
    auto registry = wl_display_get_registry(display);
    const wl_registry_listener globals{
        [](void *data, wl_registry *registry, uint32_t id, const char *name, uint32_t) {
            auto &s = *static_cast<Session *>(data);
            if (!strcmp(name, "wl_seat") && !s.seat)
                s.seat = static_cast<wl_seat *>(wl_registry_bind(registry, id, &wl_seat_interface, 1));
            if (!strcmp(name, ext_data_control_manager_v1_interface.name))
                s.manager = static_cast<ext_data_control_manager_v1 *>(wl_registry_bind(
                    registry, id, &ext_data_control_manager_v1_interface, 1));
        },
        [](void *, wl_registry *, uint32_t) {}
    };
    wl_registry_add_listener(registry, &globals, &session);
    if (wl_display_roundtrip(display) < 0 || !session.manager || !session.seat) return 1;
    auto device = ext_data_control_manager_v1_get_data_device(session.manager, session.seat);
    using Device = ext_data_control_device_v1;
    using Offer = ext_data_control_offer_v1;
    // Discard offers without requesting their contents.
    const ext_data_control_device_v1_listener events{
        [](void *, Device *, Offer *) {},
        [](void *, Device *, Offer *offer) { if (offer) ext_data_control_offer_v1_destroy(offer); },
        [](void *, Device *) { QCoreApplication::exit(1); },
        [](void *data, Device *, Offer *offer) {
            static_cast<Session *>(data)->state.selected(offer != nullptr);
            if (offer) ext_data_control_offer_v1_destroy(offer);
        }
    };
    ext_data_control_device_v1_add_listener(device, &events, &session);
    if (wl_display_roundtrip(display) < 0) return 1;
    session.state.selected(false); // Initial offers have unknown origins.
    QSocketNotifier notifier(wl_display_get_fd(display), QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, [&] {
        if (wl_display_dispatch(display) < 0) app.exit(1);
        wl_display_flush(display);
    });

    QLocalSocket focus;
    auto drainFocus = [&] {
        while (focus.canReadLine()) session.state.event(focus.readLine());
    };
    QObject::connect(&focus, &QLocalSocket::readyRead, drainFocus);
    QObject::connect(&focus, &QLocalSocket::disconnected, [&] { app.exit(1); });
    focus.connectToServer(hyprDirectory() + "/.socket2.sock");
    if (!focus.waitForConnected(1000)) return 1;

    QLocalServer server;
    QLocalServer::removeServer(selectionSocket());
    if (!server.listen(selectionSocket())) {
        qWarning() << "Cannot listen on" << selectionSocket() << server.errorString();
        return 1;
    }
    QObject::connect(&server, &QLocalServer::newConnection, [&] {
        auto client = server.nextPendingConnection();
        if (!client) return;
        // Account for focus events queued just before the launcher started.
        focus.waitForReadyRead(0);
        drainFocus();
        client->write(session.state.available ? "1" : "0");
        QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        client->disconnectFromServer();
    });
    return app.exec();
}
