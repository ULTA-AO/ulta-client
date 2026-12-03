#include "aoapplication.h"

#include "bassmidi.h"
#include "courtroom.h"
#include "debug_functions.h"
#include "lobby.h"
#include "networkmanager.h"
#include "options.h"
#include "ulta_lock.h"
#include "ulta_version.h"

#include "widgets/aooptionsdialog.h"

static QtMessageHandler original_message_handler;
static AOApplication *message_handler_context;
void message_handler(QtMsgType type, const QMessageLogContext &context,
                     const QString &msg)
{
  // Hand the text to the debug log once, a warning raised while forwarding would loop
  static thread_local bool forwarding = false;
  if (!forwarding && message_handler_context) {
    forwarding = true;
    emit message_handler_context->qt_log_text(int(type), msg);
    forwarding = false;
  }
  original_message_handler(type, context, msg);
}

AOApplication::AOApplication(int &argc, char **argv) : QApplication(argc, argv)
{
  net_manager = new NetworkManager(this);
  discord = new AttorneyOnline::Discord();

  asset_lookup_cache.reserve(2048);

  message_handler_context = this;
  original_message_handler = qInstallMessageHandler(message_handler);

  setApplicationVersion(get_version_string());
  setApplicationDisplayName(tr("ULTA AO %1").arg(ulta_client_version()));
}

AOApplication::~AOApplication()
{
  destruct_lobby();
  destruct_courtroom();
  delete discord;
  qInstallMessageHandler(original_message_handler);
}

void AOApplication::construct_lobby()
{
  if (lobby_constructed) {
    qWarning() << "lobby was attempted constructed when it already exists";
    return;
  }

  w_lobby = new Lobby(this, net_manager);
  lobby_constructed = true;

  // Centred on the part of the screen the task bar leaves free, title bar included
  QRect area = QGuiApplication::primaryScreen()->availableGeometry();
  int x = area.x() + (area.width() - w_lobby->width()) / 2;
  int y = area.y() + qMax(0, (area.height() - w_lobby->height() - 48) / 2);
  w_lobby->move(x, y);

  if (Options::getInstance().discordEnabled())
    discord->state_lobby();

  if (demo_server)
      demo_server->deleteLater();
  demo_server = new DemoServer(this);
  w_lobby->show();
}

void AOApplication::lobby_notice(const QString &p_title, const QString &p_text)
{
  if (UltaLock::enabled && lobby_constructed)
    w_lobby->show_notice(p_title, p_text);
  else
    call_notice(p_title + "\n" + p_text);
}

void AOApplication::destruct_lobby()
{
  if (!lobby_constructed) {
    qWarning() << "lobby was attempted destructed when it did not exist";
    return;
  }

  delete w_lobby;
  w_lobby = nullptr;
  lobby_constructed = false;
}

void AOApplication::construct_courtroom()
{
  if (courtroom_constructed) {
    qWarning() << "courtroom was attempted constructed when it already exists";
    return;
  }

  w_courtroom = new Courtroom(this);
  courtroom_constructed = true;

  QRect geometry = QGuiApplication::primaryScreen()->geometry();
  int x = (geometry.width() - w_courtroom->width()) / 2;
  int y = (geometry.height() - w_courtroom->height()) / 2;
  w_courtroom->move(x, y);

  if (demo_server != nullptr) {
    QObject::connect(demo_server, &DemoServer::skip_timers,
                     w_courtroom, &Courtroom::skip_clocks);
  }
  else {
    qWarning() << "demo server did not exist during courtroom construction";
  }
}

void AOApplication::destruct_courtroom()
{
  if (!courtroom_constructed) {
    qWarning() << "courtroom was attempted destructed when it did not exist";
    return;
  }

  delete w_courtroom;
  w_courtroom = nullptr;
  courtroom_constructed = false;
}

QString AOApplication::get_version_string()
{
  return QString::number(RELEASE) + "." + QString::number(MAJOR_VERSION) + "." +
         QString::number(MINOR_VERSION);
}

void AOApplication::server_disconnected()
{
  // Stop recording, later lobby traffic does not belong in the demo
  log_filename.clear();
  if (courtroom_constructed) {
    const QString l_notice =
        disconnect_notice.isEmpty() ? tr("Disconnected from server.") : disconnect_notice;
    disconnect_notice.clear();
    call_notice(l_notice);
    construct_lobby();
    destruct_courtroom();
  }
  Options::getInstance().setServerSubTheme(QString());
}

void AOApplication::loading_cancelled()
{
  destruct_courtroom();
}

void AOApplication::call_settings_menu()
{
    AOOptionsDialog* l_dialog = new AOOptionsDialog(nullptr, this);
    if (courtroom_constructed) {
        connect(l_dialog, &AOOptionsDialog::reloadThemeRequest,
                w_courtroom, &Courtroom::on_reload_theme_clicked);
        connect(l_dialog, &AOOptionsDialog::emoteLookChanged, w_courtroom,
                &Courtroom::refresh_emote_icons);
        connect(l_dialog, &AOOptionsDialog::audioDeviceChanged, w_courtroom,
                [this]() { w_courtroom->reload_audio_device(false); });
    }

    if(lobby_constructed) {
    }
    l_dialog->exec();
    delete l_dialog;

    // Re-apply the courtroom style sheet in case it was lost while the dialog was open
    if (courtroom_constructed && w_courtroom)
      w_courtroom->set_stylesheets();
}

// Callback for when BASS device is lost
// Only actually used for music syncs
void CALLBACK AOApplication::BASSreset(HSTREAM handle, DWORD channel,
                                       DWORD data, void *user)
{
  Q_UNUSED(handle);
  Q_UNUSED(channel);
  Q_UNUSED(data);
  Q_UNUSED(user);
  doBASSreset();
}

void AOApplication::doBASSreset()
{
  BASS_Free();
  BASS_Init(-1, 48000, BASS_DEVICE_LATENCY, nullptr, nullptr);
  load_bass_plugins();
}

bool AOApplication::audio_device_ok() const
{
  const DWORD device = BASS_GetDevice();
  if (device == static_cast<DWORD>(-1))
    return false;
  BASS_DEVICEINFO info;
  if (!BASS_GetDeviceInfo(device, &info))
    return false;
  return (info.flags & BASS_DEVICE_ENABLED) && (info.flags & BASS_DEVICE_INIT);
}

static void set_default_soundfont()
{
  const QString l_path = get_base_path() + "soundfont.sf2";
#if (defined(_WIN32) || defined(_WIN64))
  // Passed as UTF-16 so folder names with accents work
  BASS_SetConfigPtr(BASS_CONFIG_MIDI_DEFFONT | BASS_UNICODE, l_path.utf16());
#else
  BASS_SetConfigPtr(BASS_CONFIG_MIDI_DEFFONT, l_path.toUtf8().constData());
#endif
}

void AOApplication::initBASS()
{
  BASS_SetConfig(BASS_CONFIG_DEV_DEFAULT, 1);
#ifdef Q_OS_MAC
  // Keep the output running, restarting it on every sound blocks the UI
  BASS_SetConfig(BASS_CONFIG_DEV_NONSTOP, 1);
#endif
  BASS_Free();
  // Change the default audio output device to be the one the user has given
  // in his config.ini file for now.
  unsigned int a = 0;
  BASS_DEVICEINFO info;

  last_audio_error = 0;
  const QString wanted_device = session_audio_device.isEmpty()
                                    ? Options::getInstance().audioOutputDevice()
                                    : session_audio_device;
  if (wanted_device == "default") {
    BASS_Init(-1, 48000, BASS_DEVICE_LATENCY, nullptr, nullptr);
    load_bass_plugins();
  }
  else {
    for (a = 0; BASS_GetDeviceInfo(a, &info); a++) {
      if (wanted_device == info.name) {
        BASS_SetDevice(a);
        if (BASS_Init(static_cast<int>(a), 48000, BASS_DEVICE_LATENCY, nullptr,
                      nullptr)) {
          last_audio_error = 0;
          load_bass_plugins();
          qInfo() << info.name << "was set as the default audio output device.";
          set_default_soundfont();
          return;
        }
        // Device could not be opened (e.g. headphones that reconnected), remember why and use the
        // default output
        last_audio_error = BASS_ErrorGetCode();
        break;
      }
    }
    BASS_Init(-1, 48000, BASS_DEVICE_LATENCY, nullptr, nullptr);
    load_bass_plugins();
  }
  set_default_soundfont();
}

#if (defined(_WIN32) || defined(_WIN64))
void AOApplication::load_bass_plugins()
{
  BASS_PluginLoad("bassopus.dll", 0);
  BASS_PluginLoad("bassmidi.dll", 0);
}
#elif defined __APPLE__
void AOApplication::load_bass_plugins()
{
  BASS_PluginLoad("libbassopus.dylib", 0);
  BASS_PluginLoad("libbassmidi.dylib", 0);
}
#elif (defined(LINUX) || defined(__linux__))
void AOApplication::load_bass_plugins()
{
  BASS_PluginLoad("libbassopus.so", 0);
  BASS_PluginLoad("libbassmidi.so", 0);
}
#else
#error This operating system is unsupported for BASS plugins.
#endif
