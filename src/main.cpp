
#include <QImageReader>
#include "aoapplication.h"
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QFileInfo>

#include "courtroom.h"
#include "datatypes.h"
#include "lobby.h"
#include "networkmanager.h"
#include "options.h"
#include "ulta_lock.h"
#include "ulta_settings_backup.h"
#include "file_functions.h"
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QSettings>
#include <QLibraryInfo>
#include <QPluginLoader>
#include <QTranslator>
#include <QResource>
#include <QAbstractButton>
#include <QComboBox>
#include <QSlider>
#include <QTabBar>

// Clickable widgets get the pointing hand cursor, unless one was set on purpose
class ClickCursorFilter : public QObject {
public:
  using QObject::QObject;

protected:
  bool eventFilter(QObject *obj, QEvent *event) override
  {
    if (event->type() == QEvent::Show) {
      QWidget *w = qobject_cast<QWidget *>(obj);
      if (w && !w->testAttribute(Qt::WA_SetCursor) &&
          (qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w) ||
           qobject_cast<QSlider *>(w) || qobject_cast<QTabBar *>(w)))
        w->setCursor(Qt::PointingHandCursor);
    }
    return false;
  }
};

// The base folder, for what runs before the application object exists
static QString early_base_path(char *argv[])
{
  QString exe_dir;
#ifdef Q_OS_WIN
  wchar_t l_path[MAX_PATH];
  const DWORD l_len = GetModuleFileNameW(nullptr, l_path, MAX_PATH);
  exe_dir = QFileInfo(QString::fromWCharArray(l_path, static_cast<int>(l_len))).absolutePath();
#else
  exe_dir = QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
#endif
#if defined(__APPLE__)
  return exe_dir + "/../../../base/";
#else
  return pick_base_path(exe_dir);
#endif
}

// Says which settings files were read, for when a player reports a reset
static void write_settings_log(const QStringList &report)
{
  QDir().mkpath(get_logs_path());
  QFile file(get_logs_path() + "settings.log");
  const bool full = file.size() > 32 * 1024;
  if (!file.open(full ? QIODevice::WriteOnly : QIODevice::Append))
    return;
  const QString time = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss");
  for (const QString &line : report)
    file.write((time + " " + line + "\n").toUtf8());
}

// UI scale has to be known before the application object exists, so it is read
// straight from the settings file (and a --scale N argument can reset it)
static int early_ui_scale(int argc, char *argv[], const QString &base)
{
  QSettings settings(base + "ulta_config.ini", QSettings::IniFormat);
  int percent = settings.value("ui_scale", 100).toInt();
  for (int i = 1; i + 1 < argc; ++i) {
    if (QString(argv[i]) == "--scale") {
      percent = QString(argv[i + 1]).toInt();
      settings.setValue("ui_scale", qBound(Options::minUiScale(), percent, 200));
      settings.sync();
    }
  }
  return qBound(Options::minUiScale(), percent, 200);
}

int main(int argc, char *argv[])
{
  qSetMessagePattern("%{type}: %{if-category}%{category}: %{endif}%{message}");

#if defined(Q_OS_WIN) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  // Themes are laid out for 96 DPI. Without this the Windows display scaling
  // makes the text larger but not the boxes around it
  qputenv("QT_FONT_DPI", "96");
#endif

  // Before anything reads the settings
  const QString l_base = early_base_path(argv);
  const QString l_backup = UltaSettings::backup_dir();
  const QStringList l_report = UltaSettings::restore(l_base, l_backup);

  const int l_ui_scale = early_ui_scale(argc, argv, l_base);
  if (l_ui_scale != 100) {
    qputenv("QT_SCALE_FACTOR", QByteArray::number(l_ui_scale / 100.0, 'f', 2));
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Only the chosen factor, not the Windows display scale on top of it,
    // so 95% is 95% of what 100% looks like
    qputenv("QT_AUTO_SCREEN_SCALE_FACTOR", "0");
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
  }
#ifdef Q_OS_MAC
  // Draw widgets through Metal, the default raster flush is slow on Retina
  // Fractional scales draw wrongly through Metal, use the raster path then
  if (qEnvironmentVariableIsEmpty("ULTA_NO_METAL") && l_ui_scale == 100) {
    qputenv("QT_WIDGETS_RHI", "1");
    qputenv("QT_WIDGETS_RHI_BACKEND", "metal");
  }
#endif
  AOApplication main_app(argc, argv);
  main_app.installEventFilter(new ClickCursorFilter(&main_app));
  write_settings_log(l_report);
#ifdef Q_OS_MAC
  // Segoe UI is not on macOS, use the system font instead of a random fallback
  QFont::insertSubstitution("Segoe UI", ".AppleSystemUIFont");
#endif

  AOApplication::addLibraryPath(AOApplication::applicationDirPath() + "/lib");
  // Optional resource file of a theme, most themes do not have one
  const QString l_theme_rcc =
      main_app.get_real_path(VPath("themes/" + Options::getInstance().theme() + ".rcc"));
  if (!l_theme_rcc.isEmpty())
    QResource::registerResource(l_theme_rcc);

  QFontDatabase fontDatabase;
  QDirIterator it(get_base_path() + "fonts",
                  QDirIterator::Subdirectories);
  while (it.hasNext())
    fontDatabase.addApplicationFont(it.next());

  const QList<QByteArray> image_formats = QImageReader::supportedImageFormats();
  if (!image_formats.contains("apng"))
    qCritical() << "QApng plugin could not be loaded";
  if (!image_formats.contains("webp"))
    qCritical() << "QWebp plugin could not be loaded";

  QString p_language =
      Options::getInstance().language();
  if (p_language == "  " || p_language == "")
    p_language = QLocale::system().name();

  QTranslator qtTranslator;
  qtTranslator.load("qt_" + p_language,
                    QLibraryInfo::location(QLibraryInfo::TranslationsPath));
  main_app.installTranslator(&qtTranslator);

  QTranslator appTranslator;
  qDebug() << ":/resource/translations/ao_" + p_language;
  appTranslator.load("ao_" + p_language, ":/resource/translations/");
  main_app.installTranslator(&appTranslator);

  if (UltaLock::enabled) {
    // First run: start on the default theme that ships with the client
    QSettings l_ulta(get_base_path() + "ulta.ini", QSettings::IniFormat);
    l_ulta.beginGroup("theme");
    if (!l_ulta.value("default_applied", false).toBool() &&
        QDir(get_ulta_builtin_path() + "themes/ULTADefault4x3").exists()) {
      Options::getInstance().setTheme("ULTADefault4x3");
      l_ulta.setValue("default_applied", true);
    }
    l_ulta.endGroup();
  }

  main_app.construct_lobby();
  main_app.net_manager->get_server_list(std::bind(&Lobby::list_servers, main_app.w_lobby));
  main_app.net_manager->send_heartbeat();
  main_app.w_lobby->show();
  UltaSettings::save(l_base, l_backup);
  const int l_result = main_app.exec();
  UltaSettings::save(l_base, l_backup);
  return l_result;
}
