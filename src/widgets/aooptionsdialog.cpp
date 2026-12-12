#include "widgets/aooptionsdialog.h"
#include "QDesktopServices"
#include "aoapplication.h"
#include "bass.h"
#include "file_functions.h"
#include "networkmanager.h"
#include "options.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QSlider>
#include <QCollator>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResource>
#include <QSpinBox>
#include <QMessageBox>
#include <QFormLayout>
#include <QUiLoader>
#include <QVBoxLayout>

#define FROM_UI(type, name)                                                    \
  ;                                                                            \
  ui_##name = findChild<type *>(#name);

AOOptionsDialog::AOOptionsDialog(QDialog *parent, AOApplication *p_ao_app)
    : QDialog(parent)
{
  ao_app = p_ao_app;
  setupUI();
}

void AOOptionsDialog::populateAudioDevices()
{
  ui_audio_device_combobox->clear();
  ui_audio_device_combobox->addItem("default");

  // Skip BASS's own "Default" and "No sound" entries, "default" above covers it
  BASS_DEVICEINFO info;
  for (int a = 0; BASS_GetDeviceInfo(a, &info); a++) {
    const QString name = QString::fromUtf8(info.name);
    if (name.compare("default", Qt::CaseInsensitive) == 0 ||
        name.compare("no sound", Qt::CaseInsensitive) == 0)
      continue;
    ui_audio_device_combobox->addItem(name);
  }
}

template <>
void AOOptionsDialog::setWidgetData(QCheckBox *widget, const bool &value)
{
  widget->setChecked(value);
}

template <> bool AOOptionsDialog::widgetData(QCheckBox *widget) const
{
  return widget->isChecked();
}

template <>
void AOOptionsDialog::setWidgetData(QLineEdit *widget, const QString &value)
{
  widget->setText(value);
}

template <> QString AOOptionsDialog::widgetData(QLineEdit *widget) const
{
  return widget->text();
}

template <>
void AOOptionsDialog::setWidgetData(QLineEdit *widget, const uint16_t &value)
{
  widget->setText(QString::number(value));
}

template <> uint16_t AOOptionsDialog::widgetData(QLineEdit *widget) const
{
  return widget->text().toUShort();
}

template <>
void AOOptionsDialog::setWidgetData(QPlainTextEdit *widget,
                                    const QStringList &value)
{
  widget->setPlainText(value.join('\n'));
}

template <>
QStringList AOOptionsDialog::widgetData(QPlainTextEdit *widget) const
{
  return widget->toPlainText().trimmed().split('\n');
}

template <>
void AOOptionsDialog::setWidgetData(QSpinBox *widget, const int &value)
{
  widget->setValue(value);
}

template <> int AOOptionsDialog::widgetData(QSpinBox *widget) const
{
  return widget->value();
}

template <>
void AOOptionsDialog::setWidgetData(QSlider *widget, const int &value)
{
  widget->setValue(value);
}

template <> int AOOptionsDialog::widgetData(QSlider *widget) const
{
  return widget->value();
}

template <>
void AOOptionsDialog::setWidgetData(QComboBox *widget, const QString &value)
{
  for (auto i = 0; i < widget->count(); i++) {
    if (widget->itemText(i) == value) {
      widget->setCurrentIndex(i);
      return;
    }
  }
  qWarning() << "value" << value << "not found for widget"
             << widget->objectName();
}

template <> QString AOOptionsDialog::widgetData(QComboBox *widget) const
{
  return widget->currentText();
}

template <>
void AOOptionsDialog::setWidgetData(QGroupBox *widget, const bool &value)
{
  widget->setChecked(value);
}

template <> bool AOOptionsDialog::widgetData(QGroupBox *widget) const
{
  return widget->isChecked();
}

template <>
void AOOptionsDialog::setWidgetData(QListWidget *widget,
                                    const QStringList &value)
{
  widget->addItems(value);
}

template <> QStringList AOOptionsDialog::widgetData(QListWidget *widget) const
{
  QStringList paths;
  for (auto i = 1; i < widget->count(); i++) {
    paths.append(widget->item(i)->text());
  }
  return paths;
}

template <typename T, typename V>
void AOOptionsDialog::registerOption(const QString &widgetName,
                                     V (Options::*getter)() const,
                                     void (Options::*setter)(V))
{
  auto *widget = findChild<T *>(widgetName);
  if (!widget) {
    qWarning() << "could not find widget" << widgetName;
    return;
  }

  OptionEntry entry;
  entry.load = [=] {
    setWidgetData<T, V>(widget, (Options::getInstance().*getter)());
  };
  entry.save = [=] {
    (Options::getInstance().*setter)(widgetData<T, V>(widget));
  };

  optionEntries.append(entry);
}

void AOOptionsDialog::updateValues()
{
  QSet<QString> themes;
  QStringList bases = Options::getInstance().mountPaths();
  bases.push_front(get_base_path());
  bases.append(get_ulta_builtin_path()); // themes that ship with the client

  for (const QString &base : bases) {
    QStringList l_themes =
        QDir(base + "themes").entryList(QDir::Dirs | QDir::NoDotAndDotDot);

    // Resorts list to match numeric sorting found in Windows.
    QCollator l_sorting;
    l_sorting.setNumericMode(true);
    std::sort(l_themes.begin(), l_themes.end(), l_sorting);

    for (const QString &l_theme : qAsConst(l_themes)) {
      if (!themes.contains(l_theme)) {
        ui_theme_combobox->addItem(l_theme);
        themes.insert(l_theme);
      }
    }
  }

  QStringList l_subthemes =
      QDir(ao_app->get_real_path(ao_app->get_theme_path("")))
          .entryList(QDir::Dirs | QDir::NoDotAndDotDot);
  for (const QString &l_subtheme : qAsConst(l_subthemes)) {
    if (l_subtheme.toLower() != "server" && l_subtheme.toLower() != "default" &&
        l_subtheme.toLower() != "effects" && l_subtheme.toLower() != "misc") {
      ui_subtheme_combobox->addItem(l_subtheme);
    }
  }

  for (const OptionEntry &entry : qAsConst(optionEntries)) {
    entry.load();
  }
}

void AOOptionsDialog::savePressed()
{
  bool l_reload_theme_required = (ui_theme_combobox->currentText() != Options::getInstance().theme());
  const int l_old_scale = Options::getInstance().uiScale();
  const bool l_old_vp_chatbox = Options::getInstance().chatboxInViewport();
  const bool l_old_crisp = Options::getInstance().crispEmotes();
  const QString l_old_settings_subtheme = Options::getInstance().settingsSubTheme();
  const int l_old_sharpen = Options::getInstance().emoteSharpen();
  const bool l_audio_changed =
      ui_audio_device_combobox->currentText() != Options::getInstance().audioOutputDevice();
  for (const OptionEntry &entry : qAsConst(optionEntries)) {
    entry.save();
  }

  if (Options::getInstance().crispEmotes() != l_old_crisp ||
      Options::getInstance().emoteSharpen() != l_old_sharpen)
    emit emoteLookChanged();
  if (l_audio_changed) {
    // The saved device replaces any pick made from the volume menu
    ao_app->session_audio_device.clear();
    emit audioDeviceChanged();
  }
  if (Options::getInstance().uiScale() != l_old_scale) {
    QMessageBox::information(this, tr("UI scale"),
                             tr("Restart ULTA AO to apply the new UI scale."));
  }
  // The subtheme and the viewport chatbox come with their own layout
  if (Options::getInstance().settingsSubTheme() != l_old_settings_subtheme ||
      Options::getInstance().chatboxInViewport() != l_old_vp_chatbox)
    l_reload_theme_required = true;
  if (l_reload_theme_required) {
    emit reloadThemeRequest();
  }
  close();
}

void AOOptionsDialog::discardPressed() { close(); }

void AOOptionsDialog::buttonClicked(QAbstractButton *button)
{
  if (ui_settings_buttons->buttonRole(button) == QDialogButtonBox::ResetRole) {
    if (QMessageBox::question(
            this, "", "Restore default settings?\nThis can't be undone!",
            QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
      // Destructive operation.
      const QString l_old_theme = Options::getInstance().theme();
      const QString l_old_subtheme = Options::getInstance().subTheme();
      const bool l_old_vp_chatbox = Options::getInstance().chatboxInViewport();
      Options::getInstance().clearConfig();
      updateValues();
      // The theme on screen must follow the restored one, or the two get mixed
      if (l_old_theme != Options::getInstance().theme() ||
          l_old_subtheme != Options::getInstance().subTheme() ||
          l_old_vp_chatbox != Options::getInstance().chatboxInViewport())
        emit reloadThemeRequest();
    }
  }
}

void AOOptionsDialog::onReloadThemeClicked()
{
  Options::getInstance().setTheme(ui_theme_combobox->currentText());
  Options::getInstance().setSettingsSubTheme(ui_subtheme_combobox->currentText());
  Options::getInstance().setAnimatedThemeEnabled(
      ui_animated_theme_cb->isChecked());
  emit reloadThemeRequest();
  delete layout();
  delete ui_settings_widget;
  optionEntries.clear();
  setupUI();
}

void AOOptionsDialog::themeChanged(int i)
{
  ui_subtheme_combobox->clear();
  // Fill the combobox with the names of the themes.
  ui_subtheme_combobox->addItem("server");
  ui_subtheme_combobox->addItem("default");

  QStringList l_subthemes = QDir(ao_app->get_real_path(ao_app->get_theme_path(
                                     "", ui_theme_combobox->itemText(i))))
                                .entryList(QDir::Dirs | QDir::NoDotAndDotDot);

  for (const QString &l_subthemes : qAsConst(l_subthemes)) {
    if (l_subthemes.toLower() != "server" &&
        l_subthemes.toLower() != "default" &&
        l_subthemes.toLower() != "effects" && l_subthemes.toLower() != "misc") {
      ui_subtheme_combobox->addItem(l_subthemes);
    }
  }

  QString l_ressource_name = Options::getInstance().theme() + ".rcc";
  QString l_resource =
      ao_app->get_real_path(VPath("themes/" + ui_theme_combobox->currentText() + ".rcc"));
  if (l_resource.isEmpty()) {
    const QString l_old = ao_app->get_real_path(VPath("themes/" + l_ressource_name));
    if (!l_old.isEmpty())
      QResource::unregisterResource(l_old);
    return;
  }
  QResource::registerResource(l_resource);
}

void AOOptionsDialog::setupUI()
{
  QUiLoader l_loader(this);
  QFile l_uiFile(Options::getInstance().getUIAsset("options_dialog.ui"));
  if (!l_uiFile.open(QFile::ReadOnly)) {
    qWarning() << "Unable to open file " << l_uiFile.fileName();
    return;
  }

  ui_settings_widget = l_loader.load(&l_uiFile, this);

  auto l_layout = new QVBoxLayout(this);
  l_layout->addWidget(ui_settings_widget);

  // Dark look, at the size the dialog has without it
  if (styleSheet().isEmpty()) {
    const QSize l_stock_size = sizeHint();
    QFile l_style(":/resource/ulta/options_dialog.qss");
    if (l_style.open(QFile::ReadOnly))
      setStyleSheet(QString::fromUtf8(l_style.readAll()));
    resize(l_stock_size);
  }

  // General dialog element.
  FROM_UI(QDialogButtonBox, settings_buttons);

  connect(ui_settings_buttons, &QDialogButtonBox::accepted, this,
          &AOOptionsDialog::savePressed);
  connect(ui_settings_buttons, &QDialogButtonBox::rejected, this,
          &AOOptionsDialog::discardPressed);
  connect(ui_settings_buttons, &QDialogButtonBox::clicked, this,
          &AOOptionsDialog::buttonClicked);

  // Gameplay Tab
  FROM_UI(QComboBox, theme_combobox)
  connect(ui_theme_combobox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &AOOptionsDialog::themeChanged);

  registerOption<QComboBox, QString>("theme_combobox", &Options::theme,
                                     &Options::setTheme);

  FROM_UI(QComboBox, subtheme_combobox)
  registerOption<QComboBox, QString>("subtheme_combobox", &Options::settingsSubTheme,
                                     &Options::setSettingsSubTheme);

  FROM_UI(QPushButton, theme_reload_button)
  connect(ui_theme_reload_button, &QPushButton::clicked, this,
          &::AOOptionsDialog::onReloadThemeClicked);

  // Window scale, applied at the next start
  if (auto *l_form = findChild<QFormLayout *>("formLayout")) {
    auto *l_scale = new QSpinBox(this);
    l_scale->setObjectName("ui_scale_spinbox");
    l_scale->setRange(Options::minUiScale(), 200);
    l_scale->setSingleStep(5);
    l_scale->setSuffix(" %");
    l_scale->setToolTip(tr("Changes the size of the whole window. Restart the client to apply it. "
                           "If the window looks wrong afterwards, start the client with --scale 100."));
    l_form->addRow(tr("UI scale (restart to apply)"), l_scale);
    registerOption<QSpinBox, int>("ui_scale_spinbox", &Options::uiScale, &Options::setUiScale);

    auto *l_crisp = new QCheckBox(tr("Crisp emote icons"), this);
    l_crisp->setObjectName("ui_crisp_emotes_cb");
    l_crisp->setToolTip(tr("Keeps pixel art sharp when emote icons are enlarged. "
                           "Applies when you save."));
    l_form->addRow(QString(), l_crisp);
    registerOption<QCheckBox, bool>("ui_crisp_emotes_cb", &Options::crispEmotes,
                                    &Options::setCrispEmotes);

    // Experimental: sharpens the enlarged emote icons, for scales like 125%
    auto *l_sharp_row = new QWidget(this);
    auto *l_sharp_layout = new QHBoxLayout(l_sharp_row);
    l_sharp_layout->setContentsMargins(0, 0, 0, 0);
    auto *l_sharp = new QSlider(Qt::Horizontal, l_sharp_row);
    l_sharp->setObjectName("ui_emote_sharpen_slider");
    l_sharp->setRange(0, 100);
    auto *l_sharp_value = new QLabel(QStringLiteral("0%"), l_sharp_row);
    l_sharp_value->setMinimumWidth(36);
    connect(l_sharp, &QSlider::valueChanged, l_sharp_value,
            [l_sharp_value](int v) { l_sharp_value->setText(QString::number(v) + "%"); });
    l_sharp_layout->addWidget(l_sharp, 1);
    l_sharp_layout->addWidget(l_sharp_value);
    l_sharp_row->setToolTip(tr("Experimental. Adds edge contrast to emote icons that are shown larger than "
                               "their picture, which helps at in-between UI scales such as 125%. "
                               "Applies when you save."));
    l_form->addRow(tr("Emote icon sharpening (experimental)"), l_sharp_row);
    registerOption<QSlider, int>("ui_emote_sharpen_slider", &Options::emoteSharpen,
                                 &Options::setEmoteSharpen);
  }

  FROM_UI(QPushButton, theme_folder_button)
  connect(ui_theme_folder_button, &QPushButton::clicked, this, [=] {
    QString p_path = ao_app->get_real_path(ao_app->get_theme_path(
        "", ui_theme_combobox->itemText(ui_theme_combobox->currentIndex())));
    if (!dir_exists(p_path)) {
      return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(p_path));
  });

  FROM_UI(QCheckBox, animated_theme_cb)
  FROM_UI(QSpinBox, stay_time_spinbox)
  FROM_UI(QCheckBox, instant_objection_cb)
  FROM_UI(QSpinBox, text_crawl_spinbox)
  FROM_UI(QSpinBox, chat_ratelimit_spinbox)
  FROM_UI(QLineEdit, username_textbox)
  FROM_UI(QCheckBox, showname_cb)
  FROM_UI(QLineEdit, default_showname_textbox)
  FROM_UI(QLineEdit, ms_textbox)
  FROM_UI(QCheckBox, discord_cb)
  FROM_UI(QComboBox, language_combobox)
  FROM_UI(QComboBox, scaling_combobox)
  FROM_UI(QCheckBox, shake_cb)
  FROM_UI(QCheckBox, effects_cb)
  FROM_UI(QCheckBox, framenetwork_cb)
  FROM_UI(QCheckBox, colorlog_cb)
  FROM_UI(QCheckBox, stickysounds_cb)
  FROM_UI(QCheckBox, stickyeffects_cb)
  FROM_UI(QCheckBox, stickypres_cb)
  FROM_UI(QCheckBox, customchat_cb)
  FROM_UI(QCheckBox, sticker_cb)
  FROM_UI(QCheckBox, continuous_cb)
  FROM_UI(QCheckBox, category_stop_cb)
  FROM_UI(QCheckBox, sfx_on_idle_cb)
  FROM_UI(QCheckBox, vp_chatbox_cb)
  FROM_UI(QCheckBox, evidence_double_click_cb)

  registerOption<QCheckBox, bool>("animated_theme_cb",
                                  &Options::animatedThemeEnabled,
                                  &Options::setAnimatedThemeEnabled);
  registerOption<QSpinBox, int>("stay_time_spinbox", &Options::textStayTime,
                                &Options::setTextStayTime);
  registerOption<QCheckBox, bool>("instant_objection_cb",
                                  &Options::objectionSkipQueueEnabled,
                                  &Options::setObjectionSkipQueueEnabled);
  registerOption<QSpinBox, int>("text_crawl_spinbox", &Options::textCrawlSpeed,
                                &Options::setTextCrawlSpeed);
  registerOption<QSpinBox, int>("chat_ratelimit_spinbox",
                                &Options::chatRateLimit,
                                &Options::setChatRateLimit);
  registerOption<QLineEdit, QString>("username_textbox", &Options::username,
                                     &Options::setUsername);
  registerOption<QCheckBox, bool>("showname_cb",
                                  &Options::customShownameEnabled,
                                  &Options::setCustomShownameEnabled);
  registerOption<QLineEdit, QString>("default_showname_textbox",
                                     &Options::shownameOnJoin,
                                     &Options::setShownameOnJoin);
  registerOption<QLineEdit, QString>("ms_textbox",
                                     &Options::alternativeMasterserver,
                                     &Options::setAlternativeMasterserver);
  registerOption<QCheckBox, bool>("discord_cb", &Options::discordEnabled,
                                  &Options::setDiscordEnabled);
  registerOption<QComboBox, QString>("language_combobox", &Options::language,
                                     &Options::setLanguage);
  registerOption<QComboBox, QString>("scaling_combobox",
                                     &Options::defaultScalingMode,
                                     &Options::setDefaultScalingMode);

  // Populate scaling dropdown. This is necessary as we need the user data
  // embeeded into the entry.
  ui_scaling_combobox->addItem(tr("Pixel"), "fast");
  ui_scaling_combobox->addItem(tr("Smooth"), "smooth");

  registerOption<QCheckBox, bool>("shake_cb", &Options::shakeEnabled,
                                  &Options::setShakeEnabled);
  registerOption<QCheckBox, bool>("effects_cb", &Options::effectsEnabled,
                                  &Options::setEffectsEnabled);
  registerOption<QCheckBox, bool>("framenetwork_cb",
                                  &Options::networkedFrameSfxEnabled,
                                  &Options::setNetworkedFrameSfxEnabled);
  registerOption<QCheckBox, bool>("colorlog_cb", &Options::colorLogEnabled,
                                  &Options::setColorLogEnabled);
  registerOption<QCheckBox, bool>(
      "stickysounds_cb", &Options::clearSoundsDropdownOnPlayEnabled,
      &Options::setClearSoundsDropdownOnPlayEnabled);
  registerOption<QCheckBox, bool>(
      "stickyeffects_cb", &Options::clearEffectsDropdownOnPlayEnabled,
      &Options::setClearEffectsDropdownOnPlayEnabled);
  registerOption<QCheckBox, bool>("stickypres_cb",
                                  &Options::clearPreOnPlayEnabled,
                                  &Options::setClearPreOnPlayEnabled);
  registerOption<QCheckBox, bool>("customchat_cb",
                                  &Options::customChatboxEnabled,
                                  &Options::setCustomChatboxEnabled);
  registerOption<QCheckBox, bool>("sticker_cb",
                                  &Options::characterStickerEnabled,
                                  &Options::setCharacterStickerEnabled);
  registerOption<QCheckBox, bool>("continuous_cb",
                                  &Options::continuousPlaybackEnabled,
                                  &Options::setContinuousPlaybackEnabled);
  registerOption<QCheckBox, bool>("category_stop_cb",
                                  &Options::stopMusicOnCategoryEnabled,
                                  &Options::setStopMusicOnCategoryEnabled);
  registerOption<QCheckBox, bool>("sfx_on_idle_cb",
                                  &Options::playSelectedSFXOnIdle,
                                  &Options::setPlaySelectedSFXOnIdle);
  registerOption<QCheckBox, bool>("vp_chatbox_cb",
                                  &Options::chatboxInViewport,
                                  &Options::setChatboxInViewport);
  registerOption<QCheckBox, bool>("evidence_double_click_cb",
                                  &Options::evidenceDoubleClickEdit,
                                  &Options::setEvidenceDoubleClickEdit);

  // Callwords tab. This could just be a QLineEdit, but no, we decided to allow
  // people to put a billion entries in.
  FROM_UI(QPlainTextEdit, callwords_textbox)
  registerOption<QPlainTextEdit, QStringList>(
      "callwords_textbox", &Options::callwords, &Options::setCallwords);

  // Audio tab.
  FROM_UI(QComboBox, audio_device_combobox)
  populateAudioDevices();
  registerOption<QComboBox, QString>("audio_device_combobox",
                                     &Options::audioOutputDevice,
                                     &Options::setAudioOutputDevice);

  FROM_UI(QSpinBox, suppress_audio_spinbox)
  FROM_UI(QSpinBox, bliprate_spinbox)
  FROM_UI(QCheckBox, blank_blips_cb)
  FROM_UI(QCheckBox, loopsfx_cb)
  FROM_UI(QCheckBox, objectmusic_cb)
  FROM_UI(QCheckBox, disablestreams_cb)

  registerOption<QSpinBox, int>("suppress_audio_spinbox",
                                &::Options::defaultSuppressAudio,
                                &Options::setDefaultSupressedAudio);
  registerOption<QSpinBox, int>("bliprate_spinbox", &::Options::blipRate,
                                &Options::setBlipRate);
  registerOption<QCheckBox, bool>("blank_blips_cb", &Options::blankBlip,
                                  &Options::setBlankBlip);
  registerOption<QCheckBox, bool>("loopsfx_cb", &Options::loopingSfx,
                                  &Options::setLoopingSfx);
  registerOption<QCheckBox, bool>("objectmusic_cb",
                                  &Options::objectionStopMusic,
                                  &Options::setObjectionStopMusic);
  registerOption<QCheckBox, bool>("disablestreams_cb",
                                  &Options::streamingEnabled,
                                  &Options::setStreamingEnabled);

  // Asset tab
  FROM_UI(QListWidget, mount_list)
  auto *defaultMount =
      new QListWidgetItem(tr("%1 (default)").arg(get_base_path()));
  defaultMount->setFlags(Qt::ItemFlag::NoItemFlags);
  ui_mount_list->addItem(defaultMount);
  registerOption<QListWidget, QStringList>("mount_list", &Options::mountPaths,
                                           &Options::setMountPaths);

  FROM_UI(QPushButton, mount_add)
  connect(ui_mount_add, &QPushButton::clicked, this, [this] {
    QString path = QFileDialog::getExistingDirectory(
        this, tr("Select a base folder"), QApplication::applicationDirPath(),
        QFileDialog::ShowDirsOnly);
    if (path.isEmpty()) {
      return;
    }
    QDir dir(QApplication::applicationDirPath());
    QString relative = dir.relativeFilePath(path);
    if (!relative.contains("../")) {
      path = relative;
    }
    QListWidgetItem *dir_item = new QListWidgetItem(path);
    ui_mount_list->addItem(dir_item);
    ui_mount_list->setCurrentItem(dir_item);

    // quick hack to update buttons
    emit ui_mount_list->itemSelectionChanged();
  });

  FROM_UI(QPushButton, mount_remove)
  connect(ui_mount_remove, &QPushButton::clicked, this, [this] {
    auto selected = ui_mount_list->selectedItems();
    if (selected.isEmpty()) return;
    delete selected[0];
    emit ui_mount_list->itemSelectionChanged();
    asset_cache_dirty = true;
  });

  FROM_UI(QPushButton, mount_up)
  connect(ui_mount_up, &QPushButton::clicked, this, [this] {
    auto selected = ui_mount_list->selectedItems();
    if (selected.isEmpty()) return;
    auto *item = selected[0];
    int row = ui_mount_list->row(item);
    ui_mount_list->takeItem(row);
    int new_row = qMax(1, row - 1);
    ui_mount_list->insertItem(new_row, item);
    ui_mount_list->setCurrentRow(new_row);
    asset_cache_dirty = true;
  });

  FROM_UI(QPushButton, mount_down)
  connect(ui_mount_down, &QPushButton::clicked, this, [this] {
    auto selected = ui_mount_list->selectedItems();
    if (selected.isEmpty()) return;
    auto *item = selected[0];
    int row = ui_mount_list->row(item);
    ui_mount_list->takeItem(row);
    int new_row = qMin(ui_mount_list->count() + 1, row + 1);
    ui_mount_list->insertItem(new_row, item);
    ui_mount_list->setCurrentRow(new_row);
    asset_cache_dirty = true;
  });

  FROM_UI(QPushButton, mount_clear_cache)
  connect(ui_mount_clear_cache, &QPushButton::clicked, this, [this] {
    asset_cache_dirty = true;
    ui_mount_clear_cache->setEnabled(false);
  });

  connect(ui_mount_list, &QListWidget::itemSelectionChanged, this, [this] {
    auto selected_items = ui_mount_list->selectedItems();
    bool row_selected = !ui_mount_list->selectedItems().isEmpty();
    ui_mount_remove->setEnabled(row_selected);
    ui_mount_up->setEnabled(row_selected);
    ui_mount_down->setEnabled(row_selected);

    if (!row_selected) return;

    int row = ui_mount_list->row(selected_items[0]);
    if (row <= 1) ui_mount_up->setEnabled(false);
    if (row >= ui_mount_list->count() - 1) ui_mount_down->setEnabled(false);
  });

  // Logging tab
  FROM_UI(QCheckBox, downwards_cb)
  FROM_UI(QSpinBox, length_spinbox)
  FROM_UI(QCheckBox, log_newline_cb)
  FROM_UI(QSpinBox, log_margin_spinbox)
  FROM_UI(QLabel, log_timestamp_format_lbl)
  FROM_UI(QComboBox, log_timestamp_format_combobox)

  registerOption<QCheckBox, bool>("downwards_cb",
                                  &Options::logDirectionDownwards,
                                  &Options::setLogDirectionDownwards);
  registerOption<QSpinBox, int>("length_spinbox", &Options::maxLogSize,
                                &Options::setMaxLogSize);
  registerOption<QCheckBox, bool>("log_newline_cb", &Options::logNewline,
                                  &Options::setLogNewline);
  registerOption<QSpinBox, int>("log_margin_spinbox", &Options::logMargin,
                                &Options::setLogMargin);

  FROM_UI(QCheckBox, log_timestamp_cb)
  registerOption<QCheckBox, bool>("log_timestamp_cb",
                                  &Options::logTimestampEnabled,
                                  &Options::setLogTimestampEnabled);
  connect(ui_log_timestamp_cb, &QCheckBox::stateChanged, this,
          &::AOOptionsDialog::timestampCbChanged);
  ui_log_timestamp_format_lbl->setText(
      tr("Log timestamp format:\n") +
      QDateTime::currentDateTime().toString(
          Options::getInstance().logTimestampFormat()));

  FROM_UI(QComboBox, log_timestamp_format_combobox)
  registerOption<QComboBox, QString>("log_timestamp_format_combobox",
                                     &Options::logTimestampFormat,
                                     &Options::setLogTimestampFormat);
  connect(ui_log_timestamp_format_combobox, &QComboBox::currentTextChanged,
          this, &::AOOptionsDialog::onTimestampFormatEdited);

  QString l_current_format = Options::getInstance().logTimestampFormat();

  ui_log_timestamp_format_combobox->setCurrentText(l_current_format);

  if (!Options::getInstance().logTimestampEnabled()) {
    ui_log_timestamp_format_combobox->setDisabled(true);
  }

  FROM_UI(QCheckBox, log_ic_actions_cb)
  FROM_UI(QCheckBox, desync_logs_cb)
  FROM_UI(QCheckBox, log_text_cb)

  registerOption<QCheckBox, bool>("log_ic_actions_cb", &Options::logIcActions,
                                  &Options::setLogIcActions);
  registerOption<QCheckBox, bool>("desync_logs_cb",
                                  &Options::desynchronisedLogsEnabled,
                                  &Options::setDesynchronisedLogsEnabled);
  registerOption<QCheckBox, bool>("log_text_cb", &Options::logToTextFileEnabled,
                                  &Options::setLogToTextFileEnabled);
  registerOption<QCheckBox, bool>("log_demo_cb", &Options::logToDemoFileEnabled,
                                  &Options::setLogToDemoFileEnabled);

  updateValues();
}

void AOOptionsDialog::onTimestampFormatEdited()
{
  ui_log_timestamp_format_lbl->setText(
      tr("Log timestamp format:\n") +
      QDateTime::currentDateTime().toString(
          ui_log_timestamp_format_combobox->currentText()));
}

void AOOptionsDialog::timestampCbChanged(int state)
{
  ui_log_timestamp_format_combobox->setDisabled(state == 0);
}

#if (defined(_WIN32) || defined(_WIN64))
bool AOOptionsDialog::needsDefaultAudioDevice() { return true; }
#elif (defined(LINUX) || defined(__linux__))
bool AOOptionsDialog::needsDefaultAudioDevice() { return false; }
#elif defined __APPLE__
bool AOOptionsDialog::needsDefaultAudioDevice() { return true; }
#else
#error This operating system is not supported.
#endif
