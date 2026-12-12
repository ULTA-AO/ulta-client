#include "file_functions.h"
#include "aoapplication.h"
#include <QRegularExpression>
#include "ulta_version.h"
#include "ulta_lock.h"

#include "courtroom.h"
#include "debug_functions.h"
#include "hardware_functions.h"
#include "lobby.h"
#include "networkmanager.h"
#include "options.h"

void AOApplication::append_to_demofile(QString packet_string)
{
    if (Options::getInstance().logToDemoFileEnabled() && !log_filename.isEmpty())
    {
        QString path = log_filename.left(log_filename.size() - 4) + ".demo";
        if (!demo_timer.isValid())
            demo_timer.start();
        else
            append_to_file("wait#"+ QString::number(demo_timer.restart()) + "#%", path, true);
        append_to_file(packet_string, path, true);
    }
}

void AOApplication::server_packet_received(AOPacket *p_packet)
{
  QStringList f_contents_encoded = p_packet->get_contents();
  QString f_packet_encoded = p_packet->to_string();
  p_packet->net_decode();

  QString header = p_packet->get_header();
  QStringList f_contents = p_packet->get_contents();
  QString f_packet = p_packet->to_string();

  bool log_to_demo = true;

#ifdef DEBUG_NETWORK
  if (header != "checkconnection")
    qDebug() << "R:" << f_packet;
#endif

  if (header == "decryptor") {
    if (f_contents.size() == 0)
      goto end;

    // default(legacy) values
    yellow_text_supported = false;
    prezoom_supported = false;
    flipping_supported = false;
    custom_objection_supported = false;
    desk_mod_supported = false;
    evidence_supported = false;
    cccc_ic_supported = false;
    arup_supported = false;
    casing_alerts_supported = false;
    modcall_reason_supported = false;
    looping_sfx_supported = false;
    additive_text_supported = false;
    effects_supported = false;
    y_offset_supported = false;

    QString f_hdid;
    f_hdid = get_hdid();

    QStringList f_contents = {f_hdid};
    AOPacket *hi_packet = new AOPacket("HI", f_contents);
    send_server_packet(hi_packet);
    log_to_demo = false;
  }
  else if (header == "ID") {
    if (f_contents.size() < 2)
      goto end;

    client_id = f_contents.at(0).toInt();
    server_software = f_contents.at(1);

    // Send the ID reply before server_connected. Otherwise Direct Connect sends askchaa first and the
    // courtroom is built before FL arrives, so the pair button stays hidden
    QStringList f_contents = {"AO2", get_version_string()};
    send_server_packet(new AOPacket("ID", f_contents));

    net_manager->server_connected(true);
  }
  else if (header == "CT") {
    if (!courtroom_constructed || f_contents.size() < 2) {
      goto end;
}

    if (f_contents.size() == 3)
      w_courtroom->append_server_chatmessage(
          f_contents.at(0), f_contents.at(1), f_contents.at(2));
    else
      w_courtroom->append_server_chatmessage(f_contents.at(0),
                                             f_contents.at(1), "0");
  }
  else if (header == "FL") {
    yellow_text_supported = false;
    prezoom_supported = false;
    flipping_supported = false;
    custom_objection_supported = false;
    desk_mod_supported = false;
    evidence_supported = false;
    cccc_ic_supported = false;
    arup_supported = false;
    casing_alerts_supported = false;
    modcall_reason_supported = false;
    looping_sfx_supported = false;
    additive_text_supported = false;
    effects_supported = false;
    expanded_desk_mods_supported = false;
    auth_packet_supported = false;
    ulta_supported = false;
    ulta_director = true;
    if (f_packet.contains("yellowtext", Qt::CaseInsensitive))
      yellow_text_supported = true;
    if (f_packet.contains("prezoom", Qt::CaseInsensitive))
      prezoom_supported = true;
    if (f_packet.contains("flipping", Qt::CaseInsensitive))
      flipping_supported = true;
    if (f_packet.contains("customobjections", Qt::CaseInsensitive))
      custom_objection_supported = true;
    if (f_packet.contains("deskmod", Qt::CaseInsensitive))
      desk_mod_supported = true;
    if (f_packet.contains("evidence", Qt::CaseInsensitive))
      evidence_supported = true;
    if (f_packet.contains("cccc_ic_support", Qt::CaseInsensitive))
      cccc_ic_supported = true;
    if (f_packet.contains("arup", Qt::CaseInsensitive))
      arup_supported = true;
    if (f_packet.contains("casing_alerts", Qt::CaseInsensitive))
      casing_alerts_supported = true;
    if (f_packet.contains("modcall_reason", Qt::CaseInsensitive))
      modcall_reason_supported = true;
    if (f_packet.contains("looping_sfx", Qt::CaseInsensitive))
      looping_sfx_supported = true;
    if (f_packet.contains("additive", Qt::CaseInsensitive))
      additive_text_supported = true;
    if (f_packet.contains("effects", Qt::CaseInsensitive))
      effects_supported = true;
    if (f_packet.contains("y_offset", Qt::CaseInsensitive))
        y_offset_supported = true;
    if (f_packet.contains("expanded_desk_mods", Qt::CaseInsensitive))
      expanded_desk_mods_supported = true;
    if (f_packet.contains("auth_packet", Qt::CaseInsensitive))
      auth_packet_supported = true;
    if (f_packet.contains("ulta_ext", Qt::CaseInsensitive)) {
      // Announce the extension protocol, only in reply to this flag
      ulta_supported = true;
      send_server_packet(new AOPacket(
          "ULTA", {QString::number(ULTA_PROTOCOL_VERSION), ulta_client_version()}));
    }
    else if (UltaLock::enabled && !net_manager->demo_connection) {
      // Locked build: refuse a server without ULTA extensions
      net_manager->disconnect_from_server();
      if (lobby_constructed)
        w_lobby->show_offline(true);
      lobby_notice(tr("Can't join"), tr("This server doesn't support ULTA AO."));
      goto end;
    }
    log_to_demo = false;
  }
  else if (header == "PN") {
    if (!lobby_constructed || f_contents.size() < 2)
      goto end;

    w_lobby->set_player_count(f_contents.at(0).toInt(),
                              f_contents.at(1).toInt());

    if (f_contents.size() >= 3) {
        w_lobby->set_server_description(f_contents.at(2));
    }

    log_to_demo = false;
  }
  else if (header == "SI") {
    if (!lobby_constructed || f_contents.size() != 3) {
      goto end;
}

    char_list_size = f_contents.at(0).toInt();
    evidence_list_size = f_contents.at(1).toInt();
    music_list_size = f_contents.at(2).toInt();

    if (char_list_size < 0 || evidence_list_size < 0 || music_list_size < 0)
      goto end;

    loaded_chars = 0;
    loaded_evidence = 0;
    loaded_music = 0;
    generated_chars = 0;

    destruct_courtroom();
    construct_courtroom();

    courtroom_loaded = false;

    int selected_server = w_lobby->get_selected_server();
    QString server_address = "", server_name = "";
    switch (w_lobby->pageSelected()) {
    case 0:
        if (selected_server >= 0 && selected_server < server_list.size()) {
                auto info = server_list.at(selected_server);
                server_name = info.name;
                server_address =
                    QString("%1:%2").arg(info.ip, QString::number(info.port));
                window_title = server_name;
              }
        break;
    case 1:
    {
        QVector<server_type> favorite_list = Options::getInstance().favorites();
              if (selected_server >= 0 && selected_server < favorite_list.size()) {
                auto info = favorite_list.at(selected_server);
                server_name = info.name;
                server_address =
                    QString("%1:%2").arg(info.ip, QString::number(info.port));
                window_title = server_name;
              }
    }
        break;
    case 2:
        window_title = "Local Demo Recording";
        break;
    default:
        break;
    }

    if (courtroom_constructed)
      w_courtroom->set_window_title(window_title);

    AOPacket *f_packet;

    f_packet = new AOPacket("RC");
    send_server_packet(f_packet);

    // Remove any characters not accepted in folder names for the server_name
    // here
    if (Options::getInstance().logToDemoFileEnabled() && server_name != "Demo playback" &&
        !net_manager->demo_connection) {
      const QString l_folder =
          server_name.remove(QRegularExpression("[\\\\/:*?\"<>|\']"));
      this->log_filename =
          get_logs_path() + l_folder + "/" +
          QDateTime::currentDateTime().toUTC().toString("yyyy-MM-dd hh-mm-ss t") + ".log";
      this->write_to_file("Joined server " + server_name + " hosted on address " +
                              server_address + " on " +
                              QDateTime::currentDateTime().toUTC().toString(),
                          log_filename, true);
    }
    else
      this->log_filename = "";

    QCryptographicHash hash(QCryptographicHash::Algorithm::Sha256);
    hash.addData(server_address.toUtf8());
    if (Options::getInstance().discordEnabled())
      discord->state_server(server_name.toStdString(),
                            hash.result().toBase64().toStdString());
    log_to_demo = false;
  }
  else if (header == "CharsCheck") {
    if (!courtroom_constructed)
      goto end;

    for (int n_char = 0; n_char < f_contents.size(); ++n_char) {
      if (f_contents.at(n_char) == "-1")
        w_courtroom->set_taken(n_char, true);
      else
        w_courtroom->set_taken(n_char, false);
    }
    log_to_demo = false;
  }

  else if (header == "SC") {
    if (!courtroom_constructed)
      goto end;
    w_courtroom->clear_chars();
    for (int n_element = 0; n_element < f_contents.size(); ++n_element) {
      QStringList sub_elements = f_contents.at(n_element).split("&");

      AOPacket::unescape(sub_elements);

      char_type f_char;
      f_char.name = sub_elements.at(0);
      if (sub_elements.size() >= 2)
        f_char.description = sub_elements.at(1);

      // temporary. the CharsCheck packet sets this properly
      f_char.taken = false;

      w_courtroom->append_char(f_char);
    }

    if (!courtroom_loaded)
      send_server_packet(new AOPacket("RM"));
    else
      w_courtroom->character_loading_finished();
  }
  else if (header == "SM") {
    if (!courtroom_constructed || courtroom_loaded)
      goto end;

    bool musics_time = false;
    int areas = 0;

    for (int n_element = 0; n_element < f_contents.size(); ++n_element) {
      ++loaded_music;
      if (musics_time) {
        w_courtroom->append_music(f_contents.at(n_element));
      }
      else {
        if (f_contents.at(n_element).endsWith(".wav") ||
            f_contents.at(n_element).endsWith(".mp3") ||
            f_contents.at(n_element).endsWith(".mp4") ||
            f_contents.at(n_element).endsWith(".ogg") ||
            f_contents.at(n_element).endsWith(".opus")) {
          musics_time = true;
          w_courtroom->fix_last_area();
          w_courtroom->append_music(f_contents.at(n_element));
          areas--;
        }
        else {
          w_courtroom->append_area(f_contents.at(n_element));
          areas++;
        }
      }
    }

    for (int area_n = 0; area_n < areas; area_n++) {
      w_courtroom->arup_append(0, "Unknown", "Unknown", "Unknown");
    }

    send_server_packet(new AOPacket("RD"));
    log_to_demo = false;
  }
  else if (header == "FM") // Fetch music ONLY
  {
    if (!courtroom_constructed)
      goto end;

    w_courtroom->clear_music();

    for (int n_element = 0; n_element < f_contents.size(); ++n_element) {
      w_courtroom->append_music(f_contents.at(n_element));
    }

    w_courtroom->list_music();
    log_to_demo = false;
  }
  else if (header == "FA") // Fetch areas ONLY
  {
    if (!courtroom_constructed)
      goto end;

    w_courtroom->clear_areas();
    w_courtroom->arup_clear();

    for (int n_element = 0; n_element < f_contents.size(); ++n_element) {
      w_courtroom->append_area(f_contents.at(n_element));
      w_courtroom->arup_append(0, "Unknown", "Unknown", "Unknown");
    }

    w_courtroom->list_areas();
    log_to_demo = false;
  }
  else if (header == "DONE") {
    if (!courtroom_constructed)
      goto end;

    w_courtroom->character_loading_finished();
    w_courtroom->done_received();
    w_courtroom->ulta_check_theme();
    w_courtroom->update_ulta_status();

    courtroom_loaded = true;

    // One quiet notice if the server has no ULTA extensions, the ULTA widgets stay hidden
    if (net_manager->demo_connection) {
      // Demo playback: take the spectator slot so the prompt to start shows at once
      QMetaObject::invokeMethod(w_courtroom, "on_spectator_clicked", Qt::QueuedConnection);
    }
    else if (!ulta_supported) {
      w_courtroom->append_server_chatmessage(
          "ULTA AO2",
          "This server doesn't support ULTA extensions. Extra features are disabled.",
          "0");
    }

    destruct_lobby();
    log_to_demo = false;
  }
  else if (header == "ULS") {
    // Scene state from the server (fade, characters faded out), sent on joining an area and when it changes
    if (!courtroom_constructed || !ulta_supported || f_contents.size() < 4)
      goto end;
    w_courtroom->apply_scene_state(f_contents.at(0), f_contents.at(1).toInt(),
                                   f_contents.at(2) == "1", f_contents.at(3));
  }
  else if (header == "ULD") {
    // Whether this player may use narrator mode and flashbacks here
    if (!ulta_supported || f_contents.isEmpty())
      goto end;
    ulta_director = f_contents.at(0) == "1";
    if (f_contents.size() >= 3) {
      ulta_area_name = f_contents.at(1);
      ulta_area_cms = f_contents.at(2) == "-" ? QString() : f_contents.at(2);
    }
    if (courtroom_constructed)
      w_courtroom->sync_ulta_director_ui();
  }
  else if (header == "ULF") {
    // The area's flashback state (look, owner, hold)
    if (!courtroom_constructed || !ulta_supported || f_contents.size() < 3)
      goto end;
    w_courtroom->apply_flash_state(f_contents.at(0), f_contents.at(1).toInt(),
                                   f_contents.at(2) == "1");
  }
  else if (header == "BN") {
    if (!courtroom_constructed || f_contents.isEmpty())
      goto end;

    if (f_contents.size() >= 2) {
      // We have a pos included in the background packet!
        if (!f_contents.at(1).isEmpty())
          //Not touching it when its empty.
          w_courtroom->set_side(f_contents.at(1));
    }
    w_courtroom->set_background(f_contents.at(0), f_contents.size() >= 2);
  }
  else if (header == "SP") {
    if (!courtroom_constructed || f_contents.isEmpty())
      goto end;

    // We were sent a "set position" packet
    w_courtroom->set_side(f_contents.at(0));
  }
  else if (header == "SD") // Send pos dropdown
  {
    if (!courtroom_constructed || f_contents.isEmpty())
      goto end;

    w_courtroom->set_pos_dropdown(f_contents.at(0).split("*"));
  }
  // server accepting char request(CC) packet
  else if (header == "PV") {
    if (!courtroom_constructed || f_contents.size() < 3)
      goto end;
    // For some reason, args 0 and 1 are not used (from tsu3 they're client ID and a string "CID")
    w_courtroom->enter_courtroom();
    w_courtroom->set_courtroom_size();
    w_courtroom->update_character(f_contents.at(2).toInt());
  }
  else if (header == "MS") {
    if (courtroom_constructed && courtroom_loaded)
    {
      w_courtroom->chatmessage_enqueue(p_packet->get_contents());
    }
  }
  else if (header == "MC") {
    if (courtroom_constructed && courtroom_loaded)
    {
      w_courtroom->handle_song(&p_packet->get_contents());
    }
  }
  else if (header == "RT") {
    if (f_contents.isEmpty())
      goto end;
    if (courtroom_constructed) {
      if (f_contents.size() == 1)
        w_courtroom->handle_wtce(f_contents.at(0), 0);
      else if (f_contents.size() == 2)
        w_courtroom->handle_wtce(f_contents.at(0), f_contents.at(1).toInt());
      else
        w_courtroom->queue_wtce(f_contents.at(0), f_contents.at(1).toInt(),
                                f_contents.at(2).toInt(),
                                f_contents.value(3) == "line");
    }
  }
  else if (header == "HP") {
    if (courtroom_constructed && f_contents.size() >= 2)
    {
      w_courtroom->set_hp_bar(f_contents.at(0).toInt(),
                              f_contents.at(1).toInt());
    }
  }
  else if (header == "LE") {
    if (courtroom_constructed) {
      QVector<evi_type> f_evi_list;

      for (QString f_string : f_contents_encoded) {
        QStringList sub_contents = f_string.split("&");

        if (sub_contents.size() < 3)
          continue;

        // decoding has to be done here instead of on reception
        // because this packet uses & as a delimiter for some reason
        AOPacket::unescape(sub_contents);

        evi_type f_evi;
        f_evi.name = sub_contents.at(0);
        f_evi.description = sub_contents.at(1);
        f_evi.image = sub_contents.at(2);

        f_evi_list.append(f_evi);
      }

      w_courtroom->set_evidence_list(f_evi_list);
    }
  }
  else if (header == "ARUP") {
    if (courtroom_constructed && !f_contents.isEmpty()) {
      int arup_type = f_contents.at(0).toInt();
      for (int n_element = 1; n_element < f_contents.size(); n_element++) {
        w_courtroom->arup_modify(arup_type, n_element - 1,
                                 f_contents.at(n_element));
      }
      w_courtroom->list_areas();
    }
    log_to_demo = false;
  }
  else if (header == "IL") {
    if (courtroom_constructed && !f_contents.isEmpty())
      w_courtroom->set_ip_list(f_contents.at(0));
    log_to_demo = false;
  }
  else if (header == "MU") {
    if (courtroom_constructed && !f_contents.isEmpty())
      w_courtroom->set_mute(true, f_contents.at(0).toInt());
    log_to_demo = false;
  }
  else if (header == "UM") {
    if (courtroom_constructed && !f_contents.isEmpty()) {
      w_courtroom->set_mute(false, f_contents.at(0).toInt());
    log_to_demo = false;
}
  }
  else if (header == "BB") {
    if (courtroom_constructed && !f_contents.isEmpty()) {
      call_notice(f_contents.at(0));
    }
    log_to_demo = false;
  }
  else if (header == "KK") {
    if (courtroom_constructed && !f_contents.isEmpty()) {
      construct_lobby();
      destruct_courtroom();
      lobby_notice(tr("You were kicked"), tr("Reason: %1").arg(f_contents.at(0)));
    }
    log_to_demo = false;
  }
  else if (header == "KB") {
    if (courtroom_constructed && !f_contents.isEmpty()) {
      construct_lobby();
      destruct_courtroom();
      lobby_notice(tr("You are banned"), tr("Reason: %1").arg(f_contents.at(0)));
    }
    log_to_demo = false;
  }
  else if (header == "BD") {
    if (f_contents.isEmpty()) {
      goto end;
    }
    // Ban text is "reason, ID, Until", anything else is a plain message
    QRegularExpressionMatch l_ban =
        QRegularExpression("^(.*)\\r?\\nID: [^\\r\\n]*\\r?\\nUntil: (.*)$",
                           QRegularExpression::DotMatchesEverythingOption)
            .match(f_contents.at(0));
    if (l_ban.hasMatch()) {
      lobby_notice(tr("You are banned"),
                   tr("Reason: %1\nUntil: %2").arg(l_ban.captured(1).trimmed(), l_ban.captured(2).trimmed()));
    }
    else if (UltaLock::enabled && lobby_constructed) {
      const bool l_link = f_contents.at(0).contains("http");
      lobby_notice(l_link ? tr("Update required") : tr("Can't join"), f_contents.at(0));
    }
    else {
      call_notice(tr("You are banned on this server.\nReason: %1").arg(f_contents.at(0)));
    }
    log_to_demo = false;
  }
  else if (header == "ZZ") {
    if (courtroom_constructed && !f_contents.isEmpty())
      w_courtroom->mod_called(f_contents.at(0));
  }
  else if (header == "TI") { // Timer packet
    if (!courtroom_constructed || f_contents.size() < 2)
      goto end;

    // Timer ID is reserved as argument 0
    int id = f_contents.at(0).toInt();

    // Type 0 = start/resume/sync timer at time
    // Type 1 = pause timer at time
    // Type 2 = show timer
    // Type 3 = hide timer
    int type = f_contents.at(1).toInt();

    if (type == 0 || type == 1)
    {
      if (f_contents.size() < 3)
        goto end;

      // The time as displayed on the clock, in milliseconds.
      // If the number received is negative, stop the timer.
      qint64 timer_value = f_contents.at(2).toLongLong();
      if (timer_value > 0)
      {
        if (type == 0)
        {
          timer_value -= latency / 2;
          w_courtroom->start_clock(id, timer_value);
        }
        else
        {
          w_courtroom->pause_clock(id);
          w_courtroom->set_clock(id, timer_value);
        }
      }
      else
      {
        w_courtroom->stop_clock(id);
      }
    }
    else if (type == 2)
      w_courtroom->set_clock_visibility(id, true);
    else if (type == 3)
      w_courtroom->set_clock_visibility(id, false);
  }
  else if (header == "CHECK") {
    if (!courtroom_constructed)
      goto end;

    qint64 ping_time = w_courtroom->pong();
    qDebug() << "ping:" << ping_time;
    if (ping_time != -1)
      latency = ping_time;
    log_to_demo = false;
  }
  // Subtheme packet
  else if (header == "ST") {
    if (!courtroom_constructed || f_contents.isEmpty())
      goto end;
    // Subtheme reserved as argument 0
    subtheme = f_contents.at(0);

    // Check if we have subthemes set to "server"
    if (Options::getInstance().settingsSubTheme().toLower() != "server")
      // We don't. Simply acknowledge the subtheme sent by the server, but don't do anything else.
      return;

    // Reload theme request
    if (f_contents.size() > 1 && f_contents.at(1) == "1") {
      Options::getInstance().setServerSubTheme(subtheme);
      w_courtroom->on_reload_theme_clicked();
    }
  }
  // Auth packet
  else if (header == "AUTH") {
    if (!courtroom_constructed || !auth_packet_supported || f_contents.isEmpty()) {
      goto end;
}
    bool ok;
    int authenticated = f_contents.at(0).toInt(&ok);
    if (!ok) {
      qWarning() << "Malformed AUTH packet! Contents:" << f_contents.at(0);
    }

    w_courtroom->on_authentication_state_received(authenticated);
    log_to_demo = false;
  }
  else if (header == "JD") {
    if (!courtroom_constructed || f_contents.isEmpty()) {
      goto end;
    }
    bool ok;
    Courtroom::JudgeState state = static_cast<Courtroom::JudgeState>(f_contents.at(0).toInt(&ok));
    if (!ok) {
      goto end; // ignore malformed packet
    }
    w_courtroom->set_judge_state(state);
    if (w_courtroom->get_judge_state() != Courtroom::POS_DEPENDENT) { // If we receive JD -1, it means the server asks us to fall back to client-side judge buttons behavior
      w_courtroom->show_judge_controls(w_courtroom->get_judge_state() == Courtroom::SHOW_CONTROLS);
    }
    else {
      w_courtroom->set_judge_buttons(); // client-side judge behavior
    }
  }

 //AssetURL Packet
  else if (header == "ASS") {
    if (f_contents.size() > 1 || f_contents.isEmpty()) { // This can never be more than one link.
      goto end;
    }
    QUrl t_asset_url = QUrl::fromPercentEncoding(f_contents.at(0).toUtf8());
    if (t_asset_url.isValid())
    asset_url = t_asset_url.toString();
  }

  if (log_to_demo) {
    append_to_demofile(f_packet_encoded);
  }

end:

  delete p_packet;
}

void AOApplication::send_server_packet(AOPacket *p_packet)
{
  // ***NEVER*** send an unencoded packet.
  p_packet->net_encode();

  QString f_packet = p_packet->to_string();
#ifdef DEBUG_NETWORK
    qDebug() << "S:" << f_packet;
#endif
  net_manager->ship_server_packet(f_packet);

  delete p_packet;
}
