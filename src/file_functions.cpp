#include <QStandardPaths>
#include "file_functions.h"
#include <QDir>

bool file_exists(QString file_path)
{
  if (file_path.isEmpty())
    return false;

  QFileInfo check_file(file_path);

  return check_file.exists() && check_file.isFile();
}

bool dir_exists(QString dir_path)
{
  if (dir_path == "")
      return false;

  QDir check_dir(dir_path);

  return check_dir.exists();
}

bool exists(QString p_path)
{
  QFile file(p_path);

  return file.exists();
}

static bool has_content(const QString &base)
{
  for (const char *folder : {"characters", "themes", "background", "sounds", "misc", "evidence"})
    if (QDir(base + folder).exists())
      return true;
  return false;
}

QString pick_base_path(const QString &exe_dir)
{
  const QString own = exe_dir + "/base/";
  const QString up = QDir::cleanPath(exe_dir + "/../base") + "/";
  // Installed in a subfolder of an AO folder: use the base one level up
  if (!QDir(own).exists())
    return QDir(up).exists() ? up : own;
  // A base of our own holding only settings was made by a first start somewhere else, the real
  // content is one level up. The settings move along
  if (!has_content(own) && QDir(up + "characters").exists()) {
    for (const char *file : {"ulta_config.ini", "ulta.ini", "ulta_favorite_servers.ini"})
      if (QFile::exists(own + file) && !QFile::exists(up + file))
        QFile::copy(own + file, up + file);
    return up;
  }
  return own;
}

QString get_base_path()
{
#if defined(__APPLE__)
  return QCoreApplication::applicationDirPath() + "/../../../base/";
#else
  // Decided once, this is asked for with every file lookup
  static const QString base_path = pick_base_path(QCoreApplication::applicationDirPath());
  return base_path;
#endif
}

QString get_logs_path()
{
#if defined(__APPLE__)
  // Next to the .app, so an update does not touch it
  return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../../..") + "/logs/";
#else
  return QCoreApplication::applicationDirPath() + "/logs/";
#endif
}

QString get_inventories_path()
{
#if defined(__APPLE__)
  // Next to the .app like the logs, in the user's data folder if that is not writable
  const QString l_beside = QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../../..");
  if (!QFileInfo(l_beside).isWritable())
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/inventories/";
  return l_beside + "/inventories/";
#else
  return QCoreApplication::applicationDirPath() + "/inventories/";
#endif
}

QString get_ulta_builtin_path()
{
  // Next to the executable (next to the .app on macOS), in "ulta/base/".
#if defined(__APPLE__)
  // Inside the app bundle, so an update only replaces the .app
  const QString inside = QCoreApplication::applicationDirPath() + "/../Resources/ulta/base/";
  if (QDir(inside).exists())
    return inside;
  return QCoreApplication::applicationDirPath() + "/../../../ulta/base/";
#else
  return QCoreApplication::applicationDirPath() + "/ulta/base/";
#endif
}
