#include "courtroom.h"

#include "aoemotebutton.h"
#include "options.h"

void Courtroom::initialize_emotes()
{
  ui_emotes = new QWidget(this);
  ui_emotes->setObjectName("ui_emotes");

  ui_emote_left = new AOButton(this, ao_app);
  ui_emote_left->setObjectName("ui_emote_left");
  ui_emote_right = new AOButton(this, ao_app);
  ui_emote_right->setObjectName("ui_emote_right");

  ui_emote_scroll = new QScrollBar(Qt::Vertical, this);
  ui_emote_scroll->setObjectName("ui_emote_scroll");
  ui_emote_scroll->setFocusPolicy(Qt::NoFocus);
  ui_emote_scroll->hide();
  connect(ui_emote_scroll, &QScrollBar::valueChanged, this, [this](int row) {
    m_emote_first = row * emote_columns;
    set_emote_page();
  });

  for (QWidget *w : {ui_emotes, static_cast<QWidget *>(ui_emote_left),
                     static_cast<QWidget *>(ui_emote_right),
                     static_cast<QWidget *>(ui_emote_scroll)})
    w->installEventFilter(this);

  ui_emote_dropdown = new QComboBox(this);
  ui_emote_dropdown->setContextMenuPolicy(Qt::CustomContextMenu);
  ui_emote_dropdown->setObjectName("ui_emote_dropdown");

  emote_menu = new QMenu(this);
  emote_menu->setObjectName("ui_emote_menu");

  emote_preview = new AOEmotePreview(this, ao_app);
  emote_preview->setObjectName("ui_emote_preview");

  connect(ui_emote_left, &AOButton::clicked, this,
          &Courtroom::on_emote_left_clicked);
  connect(ui_emote_right, &AOButton::clicked, this,
          &Courtroom::on_emote_right_clicked);

  connect(ui_emote_dropdown, QOverload<int>::of(&QComboBox::activated), this,
          &Courtroom::on_emote_dropdown_changed);
  connect(ui_emote_dropdown,
          &AOEmoteButton::customContextMenuRequested, this,
          &Courtroom::show_emote_menu);

  connect(ui_pre, QOverload<int>::of(&QCheckBox::stateChanged), this, &Courtroom::update_emote_preview);
  connect(ui_flip, &AOButton::clicked, this, &Courtroom::update_emote_preview);
  connect(ui_pair_offset_spinbox, QOverload<int>::of(&QSpinBox::valueChanged), this,
          &Courtroom::update_emote_preview);
  connect(ui_pair_vert_offset_spinbox, QOverload<int>::of(&QSpinBox::valueChanged), this,
          &Courtroom::update_emote_preview);
}

void Courtroom::refresh_emotes()
{
  // Should properly refresh the emote list
  qDeleteAll(ui_emote_list.begin(), ui_emote_list.end());
  ui_emote_list.clear();

  set_size_and_pos(ui_emotes, "emotes");

  set_size_and_pos(ui_emote_left, "emote_left");
  ui_emote_left->set_image("arrow_left");

  set_size_and_pos(ui_emote_right, "emote_right");
  ui_emote_right->set_image("arrow_right");

  const pos_size_type scroll_design = ao_app->get_element_dimensions(
      "emote_scrollbar", "courtroom_design.ini");
  m_emote_scrolls = scroll_design.width > 0 && scroll_design.height > 0;
  if (m_emote_scrolls)
    set_size_and_pos(ui_emote_scroll, "emote_scrollbar");
  else
    ui_emote_scroll->hide();

  QPoint f_spacing = ao_app->get_button_spacing("emote_button_spacing",
                                                "courtroom_design.ini");
  QPoint p_point =
      ao_app->get_button_spacing("emote_button_size", "courtroom_design.ini");

  if (ui_emotes->width() == 0 || ui_emotes->height() == 0) { // Workaround for a nasty crash
    ui_emotes->hide();
    return;
  }

  const int button_width = p_point.x();
  int x_spacing = f_spacing.x();
  int x_mod_count = 0;

  const int button_height = p_point.y();
  int y_spacing = f_spacing.y();
  int y_mod_count = 0;

  emote_columns =
      ((ui_emotes->width() - button_width) / (x_spacing + button_width)) + 1;
  emote_rows =
      ((ui_emotes->height() - button_height) / (y_spacing + button_height)) + 1;

  max_emotes_on_page = emote_columns * emote_rows;

  QString selected_image = ao_app->get_image_suffix(ao_app->get_theme_path("emote_selected", ""), true);

  for (int n = 0; n < max_emotes_on_page; ++n) {
    int x_pos = (button_width + x_spacing) * x_mod_count;
    int y_pos = (button_height + y_spacing) * y_mod_count;

    AOEmoteButton *f_emote = new AOEmoteButton(ui_emotes, ao_app, x_pos, y_pos,
                                               button_width, button_height);
    f_emote->set_selected_image(selected_image);
    f_emote->installEventFilter(this); // wheel paging
    ui_emote_list.append(f_emote);

    f_emote->set_id(n);

    f_emote->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(f_emote, &AOEmoteButton::emote_clicked, this,
            &Courtroom::on_emote_clicked);

    connect(f_emote,
            &AOEmoteButton::customContextMenuRequested, this,
            &Courtroom::show_emote_menu);

    ++x_mod_count;

    if (x_mod_count == emote_columns) {
      ++y_mod_count;
      x_mod_count = 0;
    }
  }
}

void Courtroom::refresh_emote_icons() { set_emote_page(); }

void Courtroom::set_emote_page()
{
  if (m_cid == -1)
    return;

  int total_emotes = ao_app->get_emote_number(current_char);

  ui_emote_left->hide();
  ui_emote_right->hide();

  for (AOEmoteButton *i_button : qAsConst(ui_emote_list)) {
    i_button->hide();
  }

  if (max_emotes_on_page <= 0)
    return;

  // The first row shown, kept inside the list. Arrow themes stay on whole pages
  const int total_rows = (total_emotes + emote_columns - 1) / emote_columns;
  const int last_row =
      m_emote_scrolls ? qMax(0, total_rows - emote_rows)
                      : qMax(0, (total_rows - 1) / emote_rows * emote_rows);
  int row = qBound(0, m_emote_first / emote_columns, last_row);
  if (!m_emote_scrolls)
    row -= row % emote_rows;
  m_emote_first = row * emote_columns;

  if (m_emote_scrolls) {
    const QSignalBlocker blocker(ui_emote_scroll);
    ui_emote_scroll->setRange(0, last_row);
    ui_emote_scroll->setPageStep(emote_rows);
    ui_emote_scroll->setValue(row);
    ui_emote_scroll->setVisible(last_row > 0);
  }
  else {
    ui_emote_left->setVisible(row > 0);
    ui_emote_right->setVisible(row < last_row);
  }

  const int emotes_on_page =
      qMin(max_emotes_on_page, total_emotes - m_emote_first);

  for (int n_emote = 0;
       n_emote < emotes_on_page && n_emote < ui_emote_list.size(); ++n_emote) {
    int n_real_emote = n_emote + m_emote_first;
    AOEmoteButton *f_emote = ui_emote_list.at(n_emote);

    if (n_real_emote == current_emote)
      f_emote->set_char_image(current_char, n_real_emote, true);
    else
      f_emote->set_char_image(current_char, n_real_emote, false);

    f_emote->show();
    f_emote->setToolTip(QString::number(n_real_emote + 1) + ": " +
                        ao_app->get_emote_comment(current_char, n_real_emote));
  }
}

void Courtroom::set_emote_dropdown()
{
  ui_emote_dropdown->clear();

  int total_emotes = ao_app->get_emote_number(current_char);

  for (int n = 0; n < total_emotes; ++n) {
    ui_emote_dropdown->addItem(QString::number(n + 1) + ": " +
                               ao_app->get_emote_comment(current_char, n));
    QString icon_path = ao_app->get_image_suffix(ao_app->get_character_path(
                                                   current_char, "emotions/button" + QString::number(n + 1) + "_off"));
    ui_emote_dropdown->setItemIcon(n, QIcon(icon_path));
  }
  if (current_emote > -1 && current_emote < ui_emote_dropdown->count()) {
    ui_emote_dropdown->setCurrentIndex(current_emote);
  }
}

void Courtroom::select_emote(int p_id)
{
  int min = m_emote_first;
  int max = m_emote_first + max_emotes_on_page - 1;

  if (current_emote >= min && current_emote <= max)
    ui_emote_list.at(current_emote - m_emote_first)
        ->set_char_image(current_char, current_emote, false);

  int old_emote = current_emote;

  current_emote = p_id;

  if (current_emote >= min && current_emote <= max)
    ui_emote_list.at(current_emote - m_emote_first)
        ->set_char_image(current_char, current_emote, true);

  int emote_mod = ao_app->get_emote_mod(current_char, current_emote);

  if (old_emote == current_emote) {
    ui_pre->setChecked(!ui_pre->isChecked());
  }
  else if (!Options::getInstance().clearPreOnPlayEnabled()) {
    if (emote_mod == PREANIM || emote_mod == PREANIM_ZOOM) {
      ui_pre->setChecked(true);
    }
    else {
      ui_pre->setChecked(false);
    }
  }

  ui_emote_dropdown->setCurrentIndex(current_emote);
  update_emote_preview();
  ui_ic_chat_message->setFocus();
}

void Courtroom::update_emote_preview() {
  if (!emote_preview->isVisible()) {
    return;
  }
  QString emote;
  QString pre = ao_app->get_pre_emote(current_char, current_emote);
  if (ui_pre->isChecked() && !pre.isEmpty() && pre != "-") {
    emote = pre;
  }
  else {
    emote = "(b)" + ao_app->get_emote(current_char, current_emote);
  }
  preview_emote(emote);
}

void Courtroom::on_emote_clicked(int p_id)
{
  select_emote(p_id + m_emote_first);
}

void Courtroom::show_emote_menu(const QPoint &pos)
{
  QWidget* button = qobject_cast<QWidget*>(sender());
  int id = current_emote;
  if (qobject_cast<AOEmoteButton*>(button)) {
    AOEmoteButton* emote_button = qobject_cast<AOEmoteButton*>(sender());
    id = emote_button->get_id() + m_emote_first;
  }
  int emote_num = id;
  emote_menu->clear();
  emote_menu->setDefaultAction(emote_menu->addAction("Preview Selected", this, [=]{
    emote_preview->show();
    emote_preview->raise();
    emote_preview->set_widgets();
    update_emote_preview();
  }
  ));
  QString prefix = "";
  QString f_pre = ao_app->get_pre_emote(current_char, emote_num);
  if (!f_pre.isEmpty() && f_pre != "-") {
    emote_menu->addAction("Preview pre: " + f_pre, this, [=]{ preview_emote(f_pre); });
  }

  QString f_emote = ao_app->get_emote(current_char, emote_num);
  if (!f_emote.isEmpty()) {
    emote_menu->addAction("Preview idle: " + f_emote, this, [=]{ preview_emote("(a)" + f_emote); });
    emote_menu->addAction("Preview talk: " + f_emote, this, [=]{ preview_emote("(b)" + f_emote); });
    QStringList c_paths = {
      ao_app->get_image_suffix(ao_app->get_character_path(current_char, "(c)" + f_emote)),
      ao_app->get_image_suffix(ao_app->get_character_path(current_char, "(c)/" + f_emote))
      };
    // if there is a (c) animation
    if (file_exists(ui_vp_player_char->find_image(c_paths))) {
      emote_menu->addAction("Preview segway: " + f_emote, this, [=]{ preview_emote("(c)" + f_emote); });
    }
  }
  emote_menu->popup(button->mapToGlobal(pos));
}

void Courtroom::preview_emote(QString f_emote)
{
  emote_preview->show();
  emote_preview->raise();
  emote_preview->set_widgets();
  emote_preview->play(f_emote, current_char, ui_flip->isChecked(), ui_pair_offset_spinbox->value(), ui_pair_vert_offset_spinbox->value());
}

void Courtroom::wheel_emotes(int delta)
{
  if (m_cid == -1 || delta == 0)
    return;
  if ((delta > 0) != (m_emote_wheel > 0))
    m_emote_wheel = 0;
  // Trackpads send many small steps, add them up to whole wheel notches
  m_emote_wheel += delta;
  const int notches = m_emote_wheel / 120;
  if (notches == 0)
    return;
  m_emote_wheel -= notches * 120;
  if (m_emote_scrolls) {
    ui_emote_scroll->setValue(ui_emote_scroll->value() - notches);
    return;
  }
  // Arrow themes turn one page at a time, a swipe should not race through them
  if (m_emote_wheel_since.isValid() && m_emote_wheel_since.elapsed() < 120)
    return;
  // The arrows are only shown when there is a page that way
  if (notches > 0 && !ui_emote_left->isHidden())
    on_emote_left_clicked();
  else if (notches < 0 && !ui_emote_right->isHidden())
    on_emote_right_clicked();
  else
    return;
  m_emote_wheel_since.start();
}

void Courtroom::on_emote_left_clicked()
{
  m_emote_first -= max_emotes_on_page;

  set_emote_page();

  ui_ic_chat_message->setFocus();
}

void Courtroom::on_emote_right_clicked()
{
  m_emote_first += max_emotes_on_page;

  set_emote_page();

  ui_ic_chat_message->setFocus();
}

void Courtroom::on_emote_dropdown_changed(int p_index)
{
  select_emote(p_index);
}
