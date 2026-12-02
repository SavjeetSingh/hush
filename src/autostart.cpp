#include "autostart.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace Autostart {

QString path(const QString &directory)
{
    const QString base = directory.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart"
        : directory;
    return base + "/hush.desktop";
}

bool enabled(const QString &directory)
{
    return QFileInfo::exists(path(directory));
}

QByteArray entry()
{
    return "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=Hush\n"
           "Comment=Remove background noise from your microphone\n"
           "Exec=hush --background\n"
           "Icon=hush\n"
           "Terminal=false\n"
           "X-GNOME-Autostart-enabled=true\n";
}

bool setEnabled(bool on, const QString &directory)
{
    const QString file = path(directory);
    if (!on)
        return !QFileInfo::exists(file) || QFile::remove(file);
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile out(file);
    return out.open(QIODevice::WriteOnly) && out.write(entry()) >= 0 && out.commit();
}

} // namespace Autostart
