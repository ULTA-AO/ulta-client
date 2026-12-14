#ifndef ULTA_SETTINGS_BACKUP_H
#define ULTA_SETTINGS_BACKUP_H

#include <QString>
#include <QStringList>

// A second copy of the player's settings, kept outside the client folder.
// Every saved file carries a marker, so a file without one is a new or replaced
// file and the copy is put back over it.
namespace UltaSettings {
// Folder for the copy, one per build name
QString backup_dir();

// Puts copies back where needed. Returns one line per file for the log.
QStringList restore(const QString &base, const QString &store);

// Marks the settings files and copies them to the store
void save(const QString &base, const QString &store);
} // namespace UltaSettings

#endif // ULTA_SETTINGS_BACKUP_H
