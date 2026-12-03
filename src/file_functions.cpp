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

QString get_base_path()
{
  QString base_path = "";
#if defined(__APPLE__)
  base_path = QCoreApplication::applicationDirPath() + "/../../../base/";
#else
  base_path = QCoreApplication::applicationDirPath() + "/base/";
  // Installed in a subfolder of an AO folder: use the base one level up
  if (!QDir(base_path).exists() &&
      QDir(QCoreApplication::applicationDirPath() + "/../base/").exists())
    base_path = QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../base") + "/";
#endif
  return base_path;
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
