#include "selection.h"
#include <QLocalSocket>
#include <QProcess>

QString readPrimarySelection(const QString &pasteProgram) {
    // Read before showing the launcher, while the source window still has focus.
    QProcess paste;
    paste.start(pasteProgram, {"--primary", "--no-newline", "--type", "text"});
    if (!paste.waitForFinished(200)) {
        paste.kill();
        paste.waitForFinished(100);
        return {};
    }
    if (paste.exitStatus() != QProcess::NormalExit || paste.exitCode() != 0)
        return {};
    const QString text = QString::fromUtf8(paste.readAllStandardOutput());
    if (text.trimmed().isEmpty()) return {};

    return text;
}

QString currentSelection() {
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        QLocalSocket helper;
        helper.connectToServer(selectionSocket());
        if (!helper.waitForConnected(100) || (!helper.bytesAvailable() && !helper.waitForReadyRead(100))
            || helper.read(1) != "1") return {};
    }
    return readPrimarySelection();
}
