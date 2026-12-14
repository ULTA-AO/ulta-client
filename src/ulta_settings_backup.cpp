#include "ulta_settings_backup.h"
#include "ulta_lock.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

namespace {
const char *const FILES[] = {"ulta_config.ini", "ulta.ini"};
const char *const MARKER = "ulta_saved";

bool is_marked(const QString &path)
{
  QSettings l_ini(path, QSettings::IniFormat);
  return l_ini.value(MARKER, false).toBool();
}

// The old target stays in place if the copy fails
bool replace_file(const QString &from, const QString &to)
{
  const QString l_tmp = to + ".tmp";
  QFile::remove(l_tmp);
  if (!QFile::copy(from, l_tmp))
    return false;
  QFile::remove(to);
  return QFile::rename(l_tmp, to);
}
} // namespace

QString UltaSettings::backup_dir()
{
  QString l_name = UltaLock::enabled ? UltaLock::name() : "ULTA AO dev";
  l_name.replace('/', '_').replace('\\', '_').replace(':', '_');
  return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
         "/" + l_name + "/settings/";
}

QStringList UltaSettings::restore(const QString &base, const QString &store)
{
  QStringList l_report;
  // Never make a base folder just to hold a copy
  if (!QDir(base).exists())
    return {"no base folder at " + QDir::cleanPath(base)};

  for (const char *l_file : FILES) {
    const QString l_live = base + l_file;
    const QString l_copy = store + l_file;
    const bool l_found = QFile::exists(l_live);
    QString l_line = QDir::cleanPath(l_live) + (l_found ? ": found" : ": missing");

    if (QFile::exists(l_copy) && (!l_found || !is_marked(l_live))) {
      // Whatever gets replaced is kept next to it
      if (l_found)
        replace_file(l_live, l_live + ".old");
      l_line += replace_file(l_copy, l_live) ? ", restored from backup"
                                             : ", restore failed";
    }
    l_report.append(l_line);
  }
  return l_report;
}

void UltaSettings::save(const QString &base, const QString &store)
{
  if (!QDir().mkpath(store))
    return;

  for (const char *l_file : FILES) {
    const QString l_live = base + l_file;
    {
      QSettings l_ini(l_live, QSettings::IniFormat);
      l_ini.sync();
      // Not created here: the first run copies the stock file instead
      if (!QFile::exists(l_live))
        continue;
      l_ini.setValue(MARKER, true);
      l_ini.sync();
      // A file that cannot be read must not replace a good copy
      if (l_ini.status() != QSettings::NoError)
        continue;
    }
    replace_file(l_live, store + l_file);
  }
}
