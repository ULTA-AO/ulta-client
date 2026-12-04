#include "file_functions.h"
#include <QDesktopServices>
#include <QRegularExpression>
#include <QUrl>
#include "lobby.h"

#include "aoapplication.h"
#include "demoserver.h"
#include "networkmanager.h"
#include "ulta_lock.h"
#include "ulta_updater.h"
#include "ulta_version.h"
#include "widgets/add_server_dialog.h"
#include "widgets/direct_connect_dialog.h"
#include "widgets/edit_server_dialog.h"
#include "widgets/ulta_lobby_panel.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QScreen>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QEvent>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>

#include <QUiLoader>
#include <QTimer>

#define FROM_UI(type, name)                                                    \
  ;                                                                            \
  ui_##name = findChild<type *>(#name);

#define COMBO_RELOAD()                                                         \
  list_servers();                                                              \
  list_favorites();                                                            \
  list_demos();                                                                \
  get_motd();                                                                  \
  check_for_updates();                                                         \
  reset_selection();

Lobby::Lobby(AOApplication *p_ao_app, NetworkManager *p_net_manager)
    : QMainWindow()
{
  ao_app = p_ao_app;
  net_manager = p_net_manager;

  if (UltaLock::enabled) {
    // Locked build: the server list is exactly one entry, the baked-in one.
    server_type l_locked;
    l_locked.name = UltaLock::name();
    l_locked.desc = tr("The official ULTA AO server.");
    l_locked.ip = UltaLock::host();
    l_locked.port = UltaLock::port();
    l_locked.socket_type = TCP;
    QVector<server_type> l_list{l_locked};
    ao_app->set_server_list(l_list);
  }

  loadUI();
  COMBO_RELOAD()

  // The connection to the selected server is opened as soon as it is picked;
  // keep it alive until the player presses Connect.
  QTimer *l_keepalive = new QTimer(this);
  connect(l_keepalive, &QTimer::timeout, net_manager,
          &NetworkManager::send_keepalive);
  l_keepalive->start(60 * 1000);

  if (UltaLock::enabled) {
    // Hide everything that could point somewhere else.
    ui_direct_connect_button->setVisible(false);
    ui_add_to_favorite_button->setVisible(false);
    ui_refresh_button->setVisible(false);
    ui_connections_tabview->setTabVisible(FAVORITES, false);
    ui_connections_tabview->setTabVisible(DEMOS, false);
    ui_connections_tabview->setTabText(SERVER, tr("Server"));
    ui_serverlist_search->setVisible(false);
    // Pre-select the only server so Connect works right away.
    QTimer::singleShot(0, this, [this] {
      if (QTreeWidgetItem *l_item = ui_serverlist_tree->topLevelItem(0)) {
        ui_serverlist_tree->setCurrentItem(l_item);
        on_server_list_clicked(l_item, 0);
      }
    });
    build_ulta_panel();
  }
}

void Lobby::build_ulta_panel()
{
  // The stock lobby form stays hidden; the panel fills the whole window.
  if (QWidget *l_form = findChild<QWidget *>("lobby_form"))
    l_form->hide();
  setMinimumSize(380, 480);
  resize(520, 620);
  m_ulta_panel = new UltaLobbyPanel(UltaLock::name(), this);
  m_ulta_panel->setVersion(tr("Version %1").arg(ulta_version_label()));
  if (m_ulta_panel->hasArt()) {
    // The art keeps its shape, the window shrinks on a screen too short for it
    QSize l_size = UltaLobbyPanel::artSize();
    if (const QScreen *l_screen = QGuiApplication::primaryScreen()) {
      // Leaves space for the title bar
      const int l_room = l_screen->availableGeometry().height() - 64;
      if (l_room < l_size.height())
        l_size = l_size * (qMax(400, l_room) / qreal(l_size.height()));
    }
    setFixedSize(l_size);
  }
  m_ulta_panel->setGeometry(rect());
  m_ulta_panel->show();
  m_ulta_panel->raise();
  connect(m_ulta_panel, &UltaLobbyPanel::joinClicked, net_manager,
          &NetworkManager::join_to_server);
  connect(m_ulta_panel, &UltaLobbyPanel::joinClicked, this, [this] {
    ui_server_player_count_lbl->setText(tr("Joining Server..."));
    m_ulta_state = 1;
    ulta_sync_panel();
  });
  // Look for a newer release of the client and offer it.
  if (UltaUpdater::enabled()) {
    m_updater = new UltaUpdater(this);
    connect(m_updater, &UltaUpdater::updateAvailable, m_ulta_panel,
            [this](const QString &version, const QString &notes) {
              m_ulta_panel->showUpdate(version, notes, m_updater->required());
            });
    connect(m_ulta_panel, &UltaLobbyPanel::updateClicked, m_updater,
            &UltaUpdater::install);
    connect(m_updater, &UltaUpdater::progress, m_ulta_panel,
            &UltaLobbyPanel::setUpdateProgress);
    connect(m_updater, &UltaUpdater::installFailed, this,
            [this](const QString &why) {
              m_ulta_panel->showUpdateError(
                  tr("The update could not be installed: %1. You can download it from the ULTA AO page.")
                      .arg(why));
            });
    connect(m_updater, &UltaUpdater::restarting, this, [] {
      QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    });
    m_ulta_panel->setUpdatesEnabled(true);
    connect(m_ulta_panel, &UltaLobbyPanel::checkUpdatesClicked, this, [this] {
      m_update_manual = true;
      m_ulta_panel->showUpdateMessage(tr("Checking for updates..."), tr("One moment."), 15000);
      m_updater->check();
    });
    // Say so only when the player asked: "up to date" and "could not check".
    connect(m_updater, &UltaUpdater::upToDate, this, [this] {
      if (m_update_from_refusal) {
        m_update_from_refusal = false;
        m_ulta_panel->showNotice(tr("No update yet"),
                                 tr("The server needs a newer version than the latest release. Try again later."),
                                 tr("Try again"), 3);
        return;
      }
      if (m_update_manual)
        m_ulta_panel->showUpdateMessage(
            tr("You are up to date"),
            tr("ULTA AO %1 is the latest version.").arg(ulta_client_version()));
      m_update_manual = false;
    });
    connect(m_updater, &UltaUpdater::checkFailed, this, [this](const QString &why) {
      if (m_update_from_refusal) {
        m_update_from_refusal = false;
        m_ulta_panel->showNotice(tr("Could not check for updates"), why, tr("Try again"), 3);
        return;
      }
      if (m_update_manual)
        m_ulta_panel->showUpdateMessage(tr("Could not check for updates"), why, 9000);
      m_update_manual = false;
    });
    connect(m_updater, &UltaUpdater::updateAvailable, this, [this] {
      m_update_manual = false;
      // The player asked for the update from a refusal card: start it right away
      if (m_update_from_refusal) {
        m_update_from_refusal = false;
        m_ulta_panel->beginUpdate();
      }
    });
    QTimer::singleShot(1500, m_updater, &UltaUpdater::check);
    // Look again every few hours while the client stays open.
    QTimer *l_update_timer = new QTimer(this);
    l_update_timer->setInterval(6 * 60 * 60 * 1000);
    connect(l_update_timer, &QTimer::timeout, m_updater, &UltaUpdater::check);
    l_update_timer->start();
  }
  connect(m_ulta_panel, &UltaLobbyPanel::refreshClicked, this, [this] {
    m_ulta_auto_retry = true;
    m_notice_from_server = false;
    m_ulta_panel->clearNotice();
    ulta_retry();
  });
  connect(m_ulta_panel, &UltaLobbyPanel::noticeActionClicked, this, [this](int kind) {
    if (kind == 1 && !m_notice_url.isEmpty()) {
      QDesktopServices::openUrl(QUrl(m_notice_url));
    }
    else if (kind == 3 && m_updater) {
      m_update_from_refusal = true;
      m_ulta_panel->showUpdateMessage(tr("Checking for updates..."), tr("One moment."), 15000);
      m_updater->check();
    }
    else if (kind == 2) {
      m_ulta_auto_retry = true;
      m_notice_from_server = false;
      m_ulta_panel->clearNotice();
      ulta_retry();
    }
  });
  // If the connection to the server is lost, or never completes, try again.
  connect(net_manager, &NetworkManager::connection_lost, this, [this] {
    // A reason from the server stays, no retry loop
    if (m_notice_from_server)
      return;
    show_offline();
    show_unreachable();
    ulta_sync_panel();
  });
  m_ulta_retry_timer = new QTimer(this);
  m_ulta_retry_timer->setInterval(7000);
  connect(m_ulta_retry_timer, &QTimer::timeout, this, [this] {
    const QString status = ui_server_player_count_lbl->text();
    if (m_ulta_auto_retry && (status == tr("Connecting...") || status == tr("Offline"))) {
      show_unreachable();
      ulta_retry();
    }
  });
  m_ulta_retry_timer->start();
  connect(m_ulta_panel, &UltaLobbyPanel::optionsClicked, this,
          &Lobby::onSettingsRequested);
  connect(m_ulta_panel, &UltaLobbyPanel::demosClicked, this,
          &Lobby::on_demos_clicked);
  connect(m_ulta_panel, &UltaLobbyPanel::aboutClicked, this,
          &Lobby::on_about_clicked);
  connect(m_ulta_panel, &UltaLobbyPanel::quitClicked, this,
          [] { QCoreApplication::quit(); });
  connect(net_manager, &NetworkManager::server_connected, this, [this](bool p_ok) {
    ulta_sync_panel();
    // A demo has no Join step, go straight in
    if (p_ok && net_manager->demo_connection) {
      ui_server_player_count_lbl->setText(tr("Joining Server..."));
      net_manager->join_to_server();
    }
  });
  ulta_sync_panel();
}

void Lobby::show_unreachable()
{
  // A reason from the server stays on screen
  if (!m_ulta_panel || m_notice_from_server)
    return;
  m_ulta_panel->showNotice(tr("Can't reach the server"),
                           tr("Check your internet connection, or try again in a few minutes."),
                           tr("Try again"), 2);
}

void Lobby::show_notice(const QString &p_title, const QString &p_text)
{
  if (!m_ulta_panel)
    return;
  // A link in the message becomes the button
  QRegularExpressionMatch l_match =
      QRegularExpression("https?://[^\\s<>\"]+").match(p_text);
  m_notice_url = l_match.hasMatch() ? l_match.captured(0) : QString();
  // The button opens the link, so it is left out of the text
  QString l_text = p_text;
  if (m_notice_url.isEmpty() == false) {
    l_text.remove(m_notice_url);
    l_text.remove(QRegularExpression("\\s+(at|from|here|on)?:?\\s*$"));
    l_text = l_text.trimmed() + ".";
    l_text.replace(QRegularExpression("\\.+$"), ".");
  }
  l_text = l_text.trimmed();
  if (l_text.length() > 300)
    l_text = l_text.left(297) + "...";
  const bool l_same = m_notice_from_server && m_ulta_panel->noticeText() == l_text;
  m_notice_from_server = true;
  m_ulta_auto_retry = false;
  ui_server_player_count_lbl->setText(tr("Can't join"));
  ui_connect_button->setEnabled(false);
  m_ulta_state = 0;
  ulta_sync_panel();
  if (l_same)
    return;
  // With the updater on, the button updates the client; else it opens the link
  if (m_updater && !m_notice_url.isEmpty())
    m_ulta_panel->showNotice(p_title, l_text, tr("Update now"), 3);
  else
    m_ulta_panel->showNotice(p_title, l_text,
                             m_notice_url.isEmpty() ? QString() : tr("Open download page"), 1);
  m_ulta_panel->setStatus(tr("Can't join"), UltaLobbyPanel::Offline);
}

void Lobby::ulta_retry()
{
  // Connect to the one server again, as at start-up.
  last_index = -1;
  if (QTreeWidgetItem *l_item = ui_serverlist_tree->topLevelItem(0))
    on_server_list_clicked(l_item, 0);
}

void Lobby::ulta_sync_panel()
{
  if (!m_ulta_panel)
    return;
  const UltaLobbyPanel::State l_state =
      m_ulta_state == 2 ? UltaLobbyPanel::Online
      : m_ulta_state == 1 ? UltaLobbyPanel::Connecting
                          : UltaLobbyPanel::Offline;
  m_ulta_panel->setStatus(ui_server_player_count_lbl->text(), l_state);
  m_ulta_panel->setJoinEnabled(ui_connect_button->isEnabled());
}

void Lobby::resizeEvent(QResizeEvent *event)
{
  QMainWindow::resizeEvent(event);
  if (m_ulta_panel)
    m_ulta_panel->setGeometry(rect());
}

void Lobby::on_tab_changed(int index)
{
  switch (index) {
  case SERVER:
    current_page = SERVER;
    ui_add_to_favorite_button->setVisible(!UltaLock::enabled);
    ui_remove_from_favorites_button->setVisible(false);
    ui_add_server_button->setVisible(false);
    ui_edit_favorite_button->setVisible(false);
    ui_direct_connect_button->setVisible(!UltaLock::enabled);
    reset_selection();
    break;
  case FAVORITES:
    current_page = FAVORITES;
    ui_add_to_favorite_button->setVisible(false);
    ui_remove_from_favorites_button->setVisible(true);
    ui_add_server_button->setVisible(true);
    ui_edit_favorite_button->setVisible(true);
    ui_direct_connect_button->setVisible(false);
    reset_selection();
    break;
  case DEMOS:
    current_page = DEMOS;
    ui_add_to_favorite_button->setVisible(false);
    ui_add_server_button->setVisible(false);
    ui_remove_from_favorites_button->setVisible(false);
    ui_edit_favorite_button->setVisible(false);
    ui_direct_connect_button->setVisible(false);
    reset_selection();
    break;
  default:
    break;
  }
}

int Lobby::get_selected_server()
{
  switch (ui_connections_tabview->currentIndex()) {
  case SERVER:
    if (auto item = ui_serverlist_tree->currentItem()) {
      return item->text(0).toInt();
    }
    break;
  case FAVORITES:
    if (auto item = ui_favorites_tree->currentItem()) {
      return item->text(0).toInt();
    }
    break;
  default:
    break;
  }
  return -1;
}

int Lobby::pageSelected() { return current_page; }

void Lobby::reset_selection()
{
  last_index = -1;
  ui_server_player_count_lbl->setText(tr("Offline"));
  m_ulta_state = 0;
  ui_server_description_text->clear();

  ui_edit_favorite_button->setEnabled(false);
  ui_remove_from_favorites_button->setEnabled(false);
  ui_connect_button->setEnabled(false);
  ulta_sync_panel();
}

void Lobby::loadUI()
{
  this->setWindowTitle(tr("ULTA AO %1").arg(ulta_client_version()));
  this->setWindowIcon(QIcon(":/logo.png"));
  this->setWindowFlags((this->windowFlags() | Qt::CustomizeWindowHint));

  QUiLoader l_loader(this);
  QFile l_uiFile(Options::getInstance().getUIAsset(DEFAULT_UI));
  if (!l_uiFile.open(QFile::ReadOnly)) {
    qCritical() << "Unable to open file " << l_uiFile.fileName();
    return;
  }

  l_loader.load(&l_uiFile, this);

  FROM_UI(QLabel, game_version_lbl);
  ui_game_version_lbl->setText(
      tr("Version: %1").arg(ao_app->get_version_string()));

  FROM_UI(QPushButton, settings_button);
  connect(ui_settings_button, &QPushButton::clicked, this,
          &Lobby::onSettingsRequested);

  FROM_UI(QPushButton, about_button);
  connect(ui_about_button, &QPushButton::clicked, this,
          &Lobby::on_about_clicked);

  // Serverlist elements
  FROM_UI(QTabWidget, connections_tabview);
  ui_connections_tabview->tabBar()->setExpanding(true);
  connect(ui_connections_tabview, &QTabWidget::currentChanged, this,
          &Lobby::on_tab_changed);

  FROM_UI(QTreeWidget, serverlist_tree);
  FROM_UI(QLineEdit, serverlist_search);
  connect(ui_serverlist_tree, &QTreeWidget::itemClicked, this,
          &Lobby::on_server_list_clicked);
  connect(ui_serverlist_tree, &QTreeWidget::itemDoubleClicked, this,
          &Lobby::on_list_doubleclicked);
  connect(ui_serverlist_search, &QLineEdit::textChanged, this,
          &Lobby::on_server_search_edited);

  FROM_UI(QTreeWidget, favorites_tree);
  connect(ui_favorites_tree, &QTreeWidget::itemClicked, this,
          &Lobby::on_favorite_tree_clicked);
  connect(ui_favorites_tree, &QTreeWidget::itemDoubleClicked, this,
          &Lobby::on_list_doubleclicked);

  FROM_UI(QTreeWidget, demo_tree);
  connect(ui_demo_tree, &QTreeWidget::itemClicked, this,
          &Lobby::on_demo_clicked);
  connect(ui_demo_tree, &QTreeWidget::itemDoubleClicked, this,
          &Lobby::on_list_doubleclicked);

  FROM_UI(QPushButton, refresh_button);
  connect(ui_refresh_button, &QPushButton::released, this,
          &Lobby::on_refresh_released);

  FROM_UI(QPushButton, direct_connect_button);
  connect(ui_direct_connect_button, &QPushButton::released, this,
          &Lobby::on_direct_connect_released);

  FROM_UI(QPushButton, add_to_favorite_button)
  connect(ui_add_to_favorite_button, &QPushButton::released, this,
          &Lobby::on_add_to_fav_released);

  FROM_UI(QPushButton, add_server_button)
  ui_add_server_button->setVisible(false);
  connect(ui_add_server_button, &QPushButton::released, this,
          &Lobby::on_add_server_to_fave_released);

  FROM_UI(QPushButton, edit_favorite_button)
  ui_edit_favorite_button->setVisible(false);
  connect(ui_edit_favorite_button, &QPushButton::released, this,
          &Lobby::on_edit_favorite_released)

      FROM_UI(QPushButton, remove_from_favorites_button)
          ui_remove_from_favorites_button->setVisible(false);
  connect(ui_remove_from_favorites_button, &QPushButton::released, this,
          &Lobby::on_remove_from_fav_released);

  FROM_UI(QLabel, server_player_count_lbl)
  FROM_UI(QTextBrowser, server_description_text)
  FROM_UI(QPushButton, connect_button);
  connect(ui_connect_button, &QPushButton::released, net_manager,
          &NetworkManager::join_to_server);
  connect(ui_connect_button, &QPushButton::released, this, [=] {
    ui_server_player_count_lbl->setText(tr("Joining Server..."));
  });
  connect(net_manager, &NetworkManager::server_connected, ui_connect_button,
          &QPushButton::setEnabled);

  FROM_UI(QTextBrowser, motd_text);
  FROM_UI(QTextBrowser, game_changelog_text)
  if (ui_game_changelog_text != nullptr) {
    QString l_changelog_text = "No changelog found.";
    QFile l_changelog(get_base_path() + "changelog.md");
    if (!l_changelog.open(QFile::ReadOnly)) {
      qDebug() << "Unable to locate changelog file. Does it even exist?";
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
      ui_game_changelog_text->setMarkdown(l_changelog_text);
#else
      ui_game_changelog_text->setPlainText(
          l_changelog_text); // imperfect solution, but implementing Markdown
                             // ourselves for this edge case is out of scope
#endif
      return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    ui_game_changelog_text->setMarkdown(l_changelog.readAll());
#else
    ui_game_changelog_text->setPlainText((l_changelog.readAll()));
#endif
    l_changelog.close();

    QTabWidget *l_tabbar = findChild<QTabWidget *>("motd_changelog_tab");
    if (l_tabbar != nullptr) {
      l_tabbar->tabBar()->setExpanding(true);
    }
  }
}

void Lobby::on_refresh_released()
{
  net_manager->get_server_list(std::bind(&Lobby::list_servers, this));
  get_motd();
  list_favorites();
}

void Lobby::on_direct_connect_released()
{
  DirectConnectDialog connect_dialog(net_manager);
  connect_dialog.exec();
}

void Lobby::on_add_to_fav_released()
{
  int selection = get_selected_server();
  if (selection > -1) {
    Options::getInstance().addFavorite(ao_app->get_server_list().at(selection));
    list_favorites();
  }
}

void Lobby::on_add_server_to_fave_released()
{
  AddServerDialog l_dialog;
  l_dialog.exec();
  list_favorites();
  reset_selection();
}

void Lobby::on_edit_favorite_released()
{
  EditServerDialog l_dialog(get_selected_server());
  l_dialog.exec();
  list_favorites();
  reset_selection();
}

void Lobby::on_remove_from_fav_released()
{
  int selection = get_selected_server();
  if (selection >= 0) {
    Options::getInstance().removeFavorite(selection);
    list_favorites();
  }
}

void Lobby::on_about_clicked()
{
  QString msg =
      tr("<h2>ULTA AO %1</h2>"
         "The Attorney Online client for the ULTA community."
         "<p><b>Project lead:</b><br>"
         "Shadow (Discord: sn9p)"
         "<p><b>ULTA AO2 client testers:</b><br>"
         "Marilith Cribaum (Discord: marilithcribaum01)<br>"
         "Blade (Discord: bladetastic)<br>"
         "Michael Notback (Discord: michael_notback)<br>"
         "Walter Trite (Discord: phoenix_trite)<br>"
         "Oi Susy! (Discord: oisusy)<br>"
         "DMercury (Discord: danielmercury)<br>"
         "T. Maya (Discord: notbutz9737)<br>"
         "Random (Discord: alexstartgame)<br>"
         "Marq (Discord: marqu_ee)<br>"
         "Allora (Discord: allora)"
         "<p><b>Source code:</b><br>"
         "Client: <a href='https://github.com/ULTA-AO/ulta-client'>"
         "https://github.com/ULTA-AO/ulta-client</a><br>"
         "Server: <a href='https://github.com/ULTA-AO/tsuserverULTA'>"
         "https://github.com/ULTA-AO/tsuserverULTA</a>"
         "<p><b>ULTA AO2 bundled content:</b><br>"
         "ULTA logo, title art and title screen cover art by Marilith Cribaum "
         "(@marilithcribaum, Discord: marilithcribaum01).<br>"
         "Effects pack: Zutra's Vanilla Effects Pack v2 (CC Edition) by "
         "Zutra (Discord: _threedott).<br>"
         "Narrator content (NarratorULTA characters, chat style and voices): "
         "compiled by Michael Notback (Discord: michael_notback).<br>"
         "Server based on tsuserverCC by RealKaiser and the Case Cafe staff. "
         "Designed to be used with a Case Cafe base install (content by "
         "jooj11 and guyfugs).<br>"
         "Discord status uses discord-rpc by Discord, Inc. (MIT)."
         "<h3>General Credits</h3>"
         "<b>Major development:</b><br>"
         "OmniTroid, stonedDiscord, longbyte1, gameboyprinter, Cerapter, "
         "Crystalwarrior, Iamgoofball, in1tiate"
         "<p><b>Client development:</b><br>"
         "Cents02, windrammer, skyedeving, TrickyLeifa, Salanto, lambdcalculus"
         "<p><b>QA testing:</b><br>"
         "CaseyCazy, CedricDewitt, Chewable Tablets, CrazyJC, Fantos, "
         "Fury McFlurry, Geck, Gin-Gi, Jamania, Minx, Pandae, "
         "Robotic Overlord, Shadowlions (aka Shali), Sierra, SomeGuy, "
         "Veritas, Wiso"
         "<p><b>Translations:</b><br>"
         "k-emiko (Русский), Pyraq (Polski), scatterflower (日本語), vintprox "
         "(Русский), "
         "windrammer (Español, Português)"
         "<p><b>Special thanks:</b><br>"
         "Wiso, dyviacat (2.10 release); "
         "CrazyJC (2.8 release director) and MaximumVolty (2.8 release "
         "promotion); "
         "Remy, Hibiki, court-records.net (sprites); Qubrick (webAO); "
         "Rue (website); Draxirch (UI design); "
         "Lewdton and Argoneus (tsuserver); "
         "Fiercy, Noevain, Cronnicossy, and FanatSors (AO1); "
         "server hosts, game masters, case makers, content creators, "
         "and the whole AO2 community!"
         "<p>The Attorney Online networked visual novel project "
         "is copyright (c) 2016-2022 Attorney Online developers. Open-source "
         "licenses apply. All other assets are the property of their "
         "respective owners."
         "<p>Based on <a href='https://github.com/AttorneyOnline/AO2-Client'>"
         "Attorney Online</a> version %3.<br>"
         "Running on Qt version %2 with the BASS audio engine.")
          .arg(ulta_version_label())
          .arg(QLatin1String(QT_VERSION_STR))
          .arg(ao_app->get_version_string());
  // Scrollable and limited to the screen height, the credits list is long
  QDialog about_dialog(this);
  about_dialog.setWindowTitle(tr("About"));
  QVBoxLayout *about_layout = new QVBoxLayout(&about_dialog);
  QTextBrowser *about_text = new QTextBrowser(&about_dialog);
  about_text->setOpenExternalLinks(true);
  about_text->setFrameShape(QFrame::NoFrame);
  about_text->setHtml(msg);
  about_layout->addWidget(about_text);
  QDialogButtonBox *about_buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok, &about_dialog);
  connect(about_buttons, &QDialogButtonBox::accepted, &about_dialog,
          &QDialog::accept);
  about_layout->addWidget(about_buttons);
  const QScreen *about_screen = screen();
  const int about_max = about_screen ? about_screen->availableGeometry().height() * 8 / 10 : 600;
  about_dialog.resize(600, qMin(760, about_max));
  about_dialog.exec();
}

// clicked on an item in the serverlist
void Lobby::on_server_list_clicked(QTreeWidgetItem *p_item, int column)
{
  column = 0;
  server_type f_server;
  int n_server = p_item->text(column).toInt();

  if (n_server == last_index) {
    return;
  }
  last_index = n_server;

  if (n_server < 0) return;

  QVector<server_type> f_server_list = ao_app->get_server_list();

  if (n_server >= f_server_list.size()) return;

  f_server = f_server_list.at(n_server);

  set_server_description(f_server.desc);

  ui_server_description_text->moveCursor(QTextCursor::Start);
  ui_server_description_text->ensureCursorVisible();
  ui_server_player_count_lbl->setText(tr("Connecting..."));

  ui_connect_button->setEnabled(false);
  m_ulta_state = 1;
  ulta_sync_panel();

  net_manager->connect_to_server(f_server);
}

// doubleclicked on an item in the serverlist so we'll connect right away
void Lobby::on_list_doubleclicked(QTreeWidgetItem *p_item, int column)
{
  Q_UNUSED(p_item)
  Q_UNUSED(column)
  ui_server_player_count_lbl->setText(tr("Joining Server..."));
  net_manager->join_to_server();
}

void Lobby::on_favorite_tree_clicked(QTreeWidgetItem *p_item, int column)
{
  column = 0;
  server_type f_server;
  int n_server = p_item->text(column).toInt();

  if (n_server == last_index) {
    return;
  }
  last_index = n_server;

  if (n_server < 0) return;

  ui_add_server_button->setEnabled(true);
  ui_edit_favorite_button->setEnabled(true);
  ui_remove_from_favorites_button->setEnabled(true);

  QVector<server_type> f_server_list = Options::getInstance().favorites();

  if (n_server >= f_server_list.size()) return;

  f_server = f_server_list.at(n_server);

  set_server_description(f_server.desc);
  ui_server_description_text->moveCursor(QTextCursor::Start);
  ui_server_description_text->ensureCursorVisible();
  ui_server_player_count_lbl->setText(tr("Connecting..."));

  ui_connect_button->setEnabled(false);

  net_manager->connect_to_server(f_server);
}

void Lobby::on_server_search_edited(QString p_text)
{
  // Iterate through all QTreeWidgetItem items
  QTreeWidgetItemIterator it(ui_serverlist_tree);
  while (*it) {
    (*it)->setHidden(p_text != "");
    ++it;
  }

  if (p_text != "") {
    // Search in metadata
    QList<QTreeWidgetItem *> clist = ui_serverlist_tree->findItems(
        ui_serverlist_search->text(), Qt::MatchContains | Qt::MatchRecursive,
        1);
    foreach (QTreeWidgetItem *item, clist) {
      if (item->parent() != nullptr) // So the category shows up too
        item->parent()->setHidden(false);
      item->setHidden(false);
    }
  }
}

void Lobby::on_demo_clicked(QTreeWidgetItem *item, int column)
{
  Q_UNUSED(column)

  if (item == nullptr) {
    return;
  }

  QString l_filepath = (get_logs_path() + "%1/%2")
                           .arg(item->data(0, Qt::DisplayRole).toString(),
                                item->data(1, Qt::DisplayRole).toString());
  ao_app->demo_server->start_server();
  server_type demo_server;
  demo_server.ip = "127.0.0.1";
  demo_server.port = ao_app->demo_server->port;
  ao_app->demo_server->set_demo_file(l_filepath);
  net_manager->connect_to_server(demo_server);
}

void Lobby::on_demos_clicked()
{
  // Own list, the stock demo tab is hidden in the locked lobby
  QDialog l_dialog(this);
  l_dialog.setWindowTitle(tr("Demos"));
  QVBoxLayout *l_layout = new QVBoxLayout(&l_dialog);
  QLabel *l_hint = new QLabel(
      tr("Recorded sessions from the logs folder. Double-click one to play it. "
         "Once it loads, send /play or > in OOC to start."),
      &l_dialog);
  l_hint->setWordWrap(true);
  l_layout->addWidget(l_hint);
  QTreeWidget *l_tree = new QTreeWidget(&l_dialog);
  l_tree->setColumnCount(2);
  l_tree->setHeaderLabels({tr("Server"), tr("Demo")});
  l_tree->setRootIsDecorated(false);
  QMultiMap<QString, QString> l_entries = ao_app->load_demo_logs_list();
  for (const QString &l_key : l_entries.uniqueKeys()) {
    for (const QString &l_entry : l_entries.values(l_key)) {
      QTreeWidgetItem *l_item = new QTreeWidgetItem(l_tree);
      l_item->setData(0, Qt::DisplayRole, l_key);
      l_item->setData(1, Qt::DisplayRole, l_entry);
    }
  }
  l_tree->sortItems(0, Qt::AscendingOrder);
  l_tree->resizeColumnToContents(0);
  l_layout->addWidget(l_tree);
  if (l_tree->topLevelItemCount() == 0)
    l_hint->setText(tr("No demos yet. Sessions you play are recorded into the logs folder."));
  QDialogButtonBox *l_buttons = new QDialogButtonBox(QDialogButtonBox::Close, &l_dialog);
  connect(l_buttons, &QDialogButtonBox::rejected, &l_dialog, &QDialog::reject);
  l_layout->addWidget(l_buttons);
  connect(l_tree, &QTreeWidget::itemDoubleClicked, this,
          [this, &l_dialog](QTreeWidgetItem *p_item, int) {
            on_demo_clicked(p_item, 0);
            l_dialog.accept();
          });
  l_dialog.resize(520, 380);
  l_dialog.exec();
}

void Lobby::onReloadThemeRequested()
{
  // The ULTA title screen has no themed parts, and rebuilding the stock form would cover it
  if (UltaLock::enabled)
    return;
  // This is destructive to the active widget data.
  // Whatever, this is lobby. Nothing here is worth saving.
  delete centralWidget();
  loadUI();
  COMBO_RELOAD()
}

void Lobby::onSettingsRequested()
{
  AOOptionsDialog options(nullptr, ao_app);
  connect(&options, &AOOptionsDialog::reloadThemeRequest, this,
          &Lobby::onReloadThemeRequested);
  options.exec();
}

void Lobby::list_servers()
{
  ui_serverlist_tree->setSortingEnabled(false);
  ui_serverlist_tree->clear();

  ui_serverlist_search->setText("");

  int i = 0;
  for (const server_type &i_server : qAsConst(ao_app->get_server_list())) {
    QTreeWidgetItem *treeItem = new QTreeWidgetItem(ui_serverlist_tree);
    treeItem->setData(0, Qt::DisplayRole, i);
    treeItem->setText(1, i_server.name);
    i++;
  }
  ui_serverlist_tree->setSortingEnabled(true);
  ui_serverlist_tree->sortItems(0, Qt::SortOrder::AscendingOrder);
  ui_serverlist_tree->resizeColumnToContents(0);
}

void Lobby::list_favorites()
{
  ui_favorites_tree->setSortingEnabled(false);
  ui_favorites_tree->clear();

  int i = 0;
  for (const server_type &i_server : Options::getInstance().favorites()) {
    QTreeWidgetItem *treeItem = new QTreeWidgetItem(ui_favorites_tree);
    treeItem->setData(0, Qt::DisplayRole, i);
    treeItem->setText(1, i_server.name);
    i++;
  }
  ui_favorites_tree->setSortingEnabled(true);
  ui_favorites_tree->sortItems(0, Qt::SortOrder::AscendingOrder);
  ui_favorites_tree->resizeColumnToContents(0);
}

void Lobby::list_demos()
{
  ui_demo_tree->setSortingEnabled(false);
  ui_demo_tree->clear();

  QMultiMap<QString, QString> m_demo_entries = ao_app->load_demo_logs_list();
  for (auto &l_key : m_demo_entries.uniqueKeys()) {
    for (const QString &l_entry : m_demo_entries.values(l_key)) {
      QTreeWidgetItem *treeItem = new QTreeWidgetItem(ui_demo_tree);
      treeItem->setData(0, Qt::DisplayRole, l_key);
      treeItem->setData(1, Qt::DisplayRole, l_entry);
    }
  }
  ui_demo_tree->setSortingEnabled(true);
  ui_demo_tree->sortItems(0, Qt::SortOrder::AscendingOrder);
  ui_demo_tree->resizeColumnToContents(0);
}

void Lobby::get_motd()
{
  if (UltaLock::enabled) {
    ui_motd_text->setHtml(tr("Welcome to ULTA AO."));
    return;
  }
  net_manager->request_document(MSDocumentType::Motd, [this](QString document) {
    if (document.isEmpty()) {
      document = tr("Couldn't get the message of the day.");
    }
    ui_motd_text->setHtml(document);
  });
}

void Lobby::check_for_updates()
{
  net_manager->request_document(
      MSDocumentType::ClientVersion, [this](QString version) {
        const QString current_version = ao_app->get_version_string();
        if (!version.isEmpty() && version != current_version) {
          ui_game_version_lbl->setText(
              tr("Version: %1 (!)").arg(current_version));
          ui_game_version_lbl->setToolTip(
              tr("New version available: %1").arg(version));
        }
      });
}

void Lobby::set_player_count(int players_online, int max_players)
{
  QString f_string =
      tr("Online: %1/%2")
          .arg(QString::number(players_online), QString::number(max_players));
  ui_server_player_count_lbl->setText(f_string);
  m_ulta_state = 2;
  m_notice_from_server = false;
  if (m_ulta_panel)
    m_ulta_panel->clearNotice();
  ulta_sync_panel();
}

void Lobby::set_server_description(const QString &server_description)
{
  ui_server_description_text->clear();
  QString result =
      server_description.toHtmlEscaped()
          .replace("\n", "<br>")
          .replace(QRegularExpression("\\b(https?://\\S+\\.\\S+)\\b"),
                   "<a href='\\1'>\\1</a>");
  ui_server_description_text->insertHtml(result);
}

Lobby::~Lobby() {}
