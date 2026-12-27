#pragma once
#include <QString>

inline QString hyprDirectory() {
    return qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
}
// Long Hyprland instance IDs leave little room in the Unix socket path.
inline QString selectionSocket(const QString &directory = hyprDirectory()) { return directory + "/hfind.sock"; }

struct SelectionState {
    bool available = false;
    void selected(bool present) { available = present; }
    void event(const QByteArray &line) {
        if (line.startsWith("activewindowv2>>")) available = false;
    }
};

QString readPrimarySelection(const QString &pasteProgram = QStringLiteral("wl-paste"));
QString currentSelection();
