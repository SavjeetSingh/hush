#pragma once

#include <QString>

// Start at login through the freedesktop autostart directory, which Omarchy's
// session (uwsm) runs at every login. Hush starts in the background there,
// with noise removal on.
namespace Autostart {

// ~/.config/autostart/hush.desktop unless a test passes its own directory.
QString path(const QString &directory = {});

bool enabled(const QString &directory = {});

// Writes or removes the entry. False when the file couldn't be changed.
bool setEnabled(bool enabled, const QString &directory = {});

QByteArray entry();

} // namespace Autostart
