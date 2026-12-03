#ifndef FILE_FUNCTIONS_H
#define FILE_FUNCTIONS_H

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QCoreApplication>

bool file_exists(QString file_path);
bool dir_exists(QString file_path);
bool exists(QString p_path);
QString get_base_path();
// Folder with content bundled with the client, searched last
QString get_ulta_builtin_path();
// Folder for session logs and demos, with a trailing slash
QString get_logs_path();
// Folder for private evidence, with a trailing slash
QString get_inventories_path();

#endif // FILE_FUNCTIONS_H
