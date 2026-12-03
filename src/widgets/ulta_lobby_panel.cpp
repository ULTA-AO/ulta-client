#include "widgets/ulta_lobby_panel.h"
#include "file_functions.h"

#include <QGraphicsOpacityEffect>
#include <QMouseEvent>
#include <QtMath>
#include <QLabel>
#include <QLinearGradient>
#include <QProgressBar>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QStyle>
#include <QVariant>
#include <QTimer>

static const char *kPanelStyle = R"(
QLabel#ulta_server_name {
  color: #c9ccd3;
}
QLabel#ulta_status {
  color: #9aa0ab;
}
QLabel#ulta_version {
  color: #5d636f;
}
QPushButton#ulta_join {
  color: #1b1405;
  border: none;
  border-radius: 26px;
  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                              stop:0 #f0c653, stop:1 #c18f1d);
}
QPushButton#ulta_join:hover {
  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                              stop:0 #f7d572, stop:1 #d29f27);
}
QPushButton#ulta_join:pressed {
  background: #b88418;
}
QPushButton#ulta_join:disabled {
  color: #7b8190;
  background: #2c313b;
}
QWidget#ulta_update_card {
  background: rgba(224, 180, 65, 0.10);
  border: 1px solid rgba(224, 180, 65, 0.60);
  border-radius: 10px;
}
QWidget#ulta_update_card[notice="true"] {
  background: rgba(214, 90, 90, 0.12);
  border: 1px solid rgba(214, 90, 90, 0.65);
}
QWidget#ulta_update_card[notice="true"] QLabel#ulta_update_title { color: #ff9a9a; }
QWidget#ulta_update_card QLabel { color: #e4e6eb; background: transparent; }
QScrollArea#ulta_update_scroll, QScrollArea#ulta_update_scroll > QWidget > QWidget { background: transparent; }
QScrollArea#ulta_update_scroll QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
QScrollArea#ulta_update_scroll QScrollBar::handle:vertical { background: rgba(224, 180, 65, 0.55); border-radius: 4px; min-height: 24px; }
QScrollArea#ulta_update_scroll QScrollBar::add-line:vertical, QScrollArea#ulta_update_scroll QScrollBar::sub-line:vertical { height: 0; }
QScrollArea#ulta_update_scroll QScrollBar::add-page:vertical, QScrollArea#ulta_update_scroll QScrollBar::sub-page:vertical { background: transparent; }
QLabel#ulta_update_title { color: #e0b441; font-weight: bold; }
QWidget#ulta_update_card QPushButton {
  color: #1b1405; border: none; border-radius: 6px; padding: 6px 14px; background: #e0b441;
}
QWidget#ulta_update_card QPushButton:disabled { color: #7b8190; background: #2c313b; }
QProgressBar#ulta_update_bar { background: #0d0f13; border: none; border-radius: 3px; max-height: 6px; }
QProgressBar#ulta_update_bar::chunk { background: #e0b441; border-radius: 3px; }
QPushButton#ulta_small {
  color: #8a909c;
  border: none;
  background: transparent;
  padding: 4px 10px;
}
QPushButton#ulta_small:hover {
  color: #e8e9ed;
}
)";

UltaLobbyPanel::UltaLobbyPanel(const QString &p_server_name, QWidget *parent)
    : QWidget(parent), m_title(QStringLiteral(":/resource/ulta/title.png"))
{
  setObjectName("ulta_lobby_panel");
  setStyleSheet(QString::fromLatin1(kPanelStyle));

  m_server_name = new QLabel(p_server_name, this);
  m_server_name->setObjectName("ulta_server_name");
  m_server_name->setAlignment(Qt::AlignCenter);

  m_join = new QPushButton(tr("Join"), this);
  m_join->setObjectName("ulta_join");
  m_join->setCursor(Qt::PointingHandCursor);
  QFont l_join_font = m_join->font();
  l_join_font.setPointSize(l_join_font.pointSize() + 3);
  l_join_font.setBold(true);
  m_join->setFont(l_join_font);
  m_join->setDefault(true);
  m_join->setEnabled(false);
  connect(m_join, &QPushButton::clicked, this, &UltaLobbyPanel::joinClicked);

  m_status = new QLabel(tr("Connecting..."), this);
  m_status->setObjectName("ulta_status");
  m_status->setAlignment(Qt::AlignCenter);

  m_version = new QLabel(this);
  m_version->setObjectName("ulta_version");

  m_check = new QPushButton(tr("Updates"), this);
  m_check->setToolTip(tr("Check for updates"));
  m_check->hide();
  m_refresh = new QPushButton(tr("Refresh"), this);
  m_options = new QPushButton(tr("Options"), this);
  m_demos = new QPushButton(tr("Demos"), this);
  m_about = new QPushButton(tr("About"), this);
  m_quit = new QPushButton(tr("Quit"), this);
  for (QPushButton *b : {m_check, m_refresh, m_demos, m_options, m_about, m_quit}) {
    b->setObjectName("ulta_small");
    b->setCursor(Qt::PointingHandCursor);
    b->setFlat(true);
  }
  connect(m_check, &QPushButton::clicked, this,
          &UltaLobbyPanel::checkUpdatesClicked);
  connect(m_refresh, &QPushButton::clicked, this,
          &UltaLobbyPanel::refreshClicked);
  connect(m_demos, &QPushButton::clicked, this, &UltaLobbyPanel::demosClicked);
  connect(m_options, &QPushButton::clicked, this,
          &UltaLobbyPanel::optionsClicked);
  connect(m_about, &QPushButton::clicked, this, &UltaLobbyPanel::aboutClicked);
  connect(m_quit, &QPushButton::clicked, this, &UltaLobbyPanel::quitClicked);

  // Update card, hidden until a newer release is found
  m_update_card = new QWidget(this);
  m_update_card->setObjectName("ulta_update_card");
  m_update_title = new QLabel(m_update_card);
  m_update_title->setObjectName("ulta_update_title");
  // Long notes scroll instead of being cut off
  m_update_scroll = new QScrollArea(m_update_card);
  m_update_scroll->setObjectName("ulta_update_scroll");
  m_update_scroll->setFrameShape(QFrame::NoFrame);
  m_update_scroll->setWidgetResizable(true);
  m_update_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_update_notes = new QLabel;
  m_update_notes->setWordWrap(true);
  m_update_notes->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  m_update_scroll->setWidget(m_update_notes);
  m_update_button = new QPushButton(tr("Update now"), m_update_card);
  m_update_button->setCursor(Qt::PointingHandCursor);
  m_update_bar = new QProgressBar(m_update_card);
  m_update_bar->setObjectName("ulta_update_bar");
  m_update_bar->setTextVisible(false);
  m_update_bar->setRange(0, 100);
  m_update_bar->hide();
  connect(m_update_button, &QPushButton::clicked, this, [this] {
    if (m_notice_mode) {
      emit noticeActionClicked(m_notice_kind);
      return;
    }
    beginUpdate();
  });
  m_update_card->hide();

  loadArt();
  layoutChildren();
}

void UltaLobbyPanel::showUpdate(const QString &p_version, const QString &p_notes, bool p_required)
{
  setCardRed(false);
  m_update_title->setText(p_required ? tr("Update %1 is required").arg(p_version)
                                     : tr("Update %1 is available").arg(p_version));
  setJoinLocked(p_required);
  m_update_notes->setText(p_notes.isEmpty() ? tr("A new version of ULTA AO is ready.") : p_notes);
  m_update_button->setText(tr("Update now"));
  m_update_button->setEnabled(true);
  m_update_button->show();
  m_update_bar->hide();
  m_update_card->show();
  layoutChildren();
  update();
}

void UltaLobbyPanel::beginUpdate()
{
  m_update_button->setEnabled(false);
  m_update_bar->setValue(0);
  m_update_bar->show();
  m_update_notes->setText(tr("Downloading the update..."));
  layoutChildren();
  emit updateClicked();
}

void UltaLobbyPanel::setUpdateProgress(int p_percent)
{
  m_update_bar->setValue(qBound(0, p_percent, 100));
}

void UltaLobbyPanel::setUpdatesEnabled(bool p_enabled)
{
  m_updates_enabled = p_enabled;
  m_check->setVisible(p_enabled);
  layoutChildren();
}

void UltaLobbyPanel::showUpdateMessage(const QString &p_title, const QString &p_text, int p_hide_ms)
{
  setCardRed(false);
  m_update_title->setText(p_title);
  m_update_notes->setText(p_text);
  m_update_button->hide();
  m_update_bar->hide();
  m_update_card->show();
  layoutChildren();
  QTimer::singleShot(p_hide_ms, this, [this, p_title] {
    // Only if it still shows this message
    if (m_update_title->text() == p_title && !m_update_button->isVisible()) {
      m_update_card->hide();
      layoutChildren();
    }
  });
}

void UltaLobbyPanel::setCardRed(bool p_red)
{
  m_notice_mode = p_red;
  m_update_card->setProperty("notice", QString(p_red ? "true" : "false"));
  m_update_card->style()->unpolish(m_update_card);
  m_update_card->style()->polish(m_update_card);
  m_update_title->style()->unpolish(m_update_title);
  m_update_title->style()->polish(m_update_title);
}

void UltaLobbyPanel::showNotice(const QString &p_title, const QString &p_text, const QString &p_action, int p_kind)
{
  setCardRed(true);
  m_notice_kind = p_kind;
  m_update_title->setText(p_title);
  m_update_notes->setText(p_text);
  m_update_bar->hide();
  m_update_button->setText(p_action);
  m_update_button->setEnabled(true);
  m_update_button->setVisible(!p_action.isEmpty());
  m_update_card->show();
  layoutChildren();
  update();
}

QString UltaLobbyPanel::noticeText() const
{
  return m_notice_mode ? m_update_notes->text() : QString();
}

void UltaLobbyPanel::clearNotice()
{
  if (!m_notice_mode)
    return;
  setCardRed(false);
  m_update_card->hide();
  layoutChildren();
  update();
}

void UltaLobbyPanel::showUpdateError(const QString &p_text)
{
  setCardRed(false);
  m_update_bar->hide();
  m_update_notes->setText(p_text);
  m_update_button->setText(tr("Try again"));
  m_update_button->setEnabled(true);
  m_update_button->show();
  m_update_card->show();
  layoutChildren();
}

void UltaLobbyPanel::setStatus(const QString &p_text, State p_state)
{
  QString color = "#9aa0ab";
  if (p_state == Online)
    color = "#5fc77a";
  else if (p_state == Connecting)
    color = "#e0b441";
  m_status->setText(QString("<span style='color:%1;'>&#9679;</span>&nbsp; %2")
                        .arg(color, p_text.toHtmlEscaped()));
}

void UltaLobbyPanel::setJoinEnabled(bool p_enabled)
{
  m_join_wanted = p_enabled;
  m_join->setEnabled(m_join_wanted && !m_join_locked);
}

void UltaLobbyPanel::setJoinLocked(bool p_locked)
{
  m_join_locked = p_locked;
  m_join->setEnabled(m_join_wanted && !m_join_locked);
  m_join->setToolTip(p_locked ? tr("Update ULTA AO first.") : QString());
}

void UltaLobbyPanel::setVersion(const QString &p_text)
{
  m_version->setText(p_text);
}

void UltaLobbyPanel::resizeEvent(QResizeEvent *)
{
  layoutChildren();
}

void UltaLobbyPanel::layoutChildren()
{
  if (hasArt()) {
    layoutArt();
    return;
  }
  const int w = width();
  const int h = height();

  const int bottom_h = 56;   // version and small buttons
  const int name_h = 22;
  const int join_h = 52;
  const int status_h = 22;
  const int gap1 = 12;       // title to server name
  const int gap2 = 36;       // server name to Join
  const int gap3 = 16;       // Join to status

  // Title gets the remaining height, up to 80% of the width
  const int fixed = name_h + gap1 + gap2 + join_h + gap3 + status_h;
  const int card_h = (m_update_card && m_update_card->isVisible()) ? 108 : 0;
  const int avail = h - bottom_h - 24 - card_h;
  const int max_w = qMin(int(w * 0.8), 620);
  const int max_h = qMax(40, avail - fixed);
  QSize title_size = m_title.size();
  title_size.scale(max_w, max_h, Qt::KeepAspectRatio);

  const int content_h = title_size.height() + fixed;
  int y = qMax(12, (avail - content_h) / 2 + 12);

  m_title_rect = QRect((w - title_size.width()) / 2, y, title_size.width(),
                       title_size.height());
  // Scale once, smooth (drawing it big looks jagged)
  const qreal dpr = devicePixelRatioF();
  m_title_scaled = m_title.scaled(
      QSize(qRound(title_size.width() * dpr), qRound(title_size.height() * dpr)),
      Qt::KeepAspectRatio, Qt::SmoothTransformation);
  m_title_scaled.setDevicePixelRatio(dpr);
  y = m_title_rect.bottom() + gap1;
  m_server_name->setGeometry(0, y, w, name_h);
  y += name_h + gap2;

  const int bw = qMin(260, w - 80);
  m_join->setGeometry((w - bw) / 2, y, bw, join_h);
  y += join_h + gap3;
  m_status->setGeometry(0, y, w, status_h);

  if (m_update_card) {
    const int cw = qMin(440, w - 40);
    m_update_card->setGeometry((w - cw) / 2, h - bottom_h - card_h, cw, card_h - 8);
    m_update_title->setGeometry(14, 8, cw - 28, 20);
    const int bw_btn = qMax(96, m_update_button->sizeHint().width() + 8);
    m_update_scroll->setGeometry(14, 30, cw - 28 - (m_update_button->isHidden() ? 0 : bw_btn + 14), card_h - 8 - 42);
    m_update_button->setGeometry(cw - 14 - bw_btn, 32, bw_btn, 28);
    m_update_bar->setGeometry(14, card_h - 8 - 14, cw - 28, 6);
  }

  const int by = h - 34;
  const QList<QPushButton *> l_buttons{m_quit, m_about, m_options, m_demos, m_refresh, m_check};
  // Footer buttons, right to left (Updates only when in use); padding shrinks
  // on a narrow window so they always fit
  int pad = 28;
  int minw = 64;
  auto total_width = [&] {
    int t = 0;
    for (QPushButton *b : l_buttons) {
      if (b == m_check && !m_updates_enabled)
        continue;
      t += qMax(minw, b->fontMetrics().horizontalAdvance(b->text()) + pad);
    }
    return t;
  };
  while (total_width() > w - 28 && pad > 10) {
    pad -= 2;
    minw = qMax(40, minw - 2);
  }
  // The version text moves above the buttons when both do not fit on one line
  const int vw = m_version->fontMetrics().horizontalAdvance(m_version->text()) + 12;
  const bool l_stack = total_width() + vw + 28 > w;
  m_version->setGeometry(14, l_stack ? by - 22 : by, qMax(vw, w / 3), 20);
  int right = w - 14;
  for (QPushButton *b : l_buttons) {
    if (b == m_check && !m_updates_enabled)
      continue;
    const int sw = qMax(minw, b->fontMetrics().horizontalAdvance(b->text()) + pad);
    right -= sw;
    b->setGeometry(right, by - 2, sw, 24);
  }
  // Repaint, the panel draws the title itself
  update();
}

void UltaLobbyPanel::paintEvent(QPaintEvent *)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::SmoothPixmapTransform);

  if (hasArt()) {
    paintArt(p);
    return;
  }

  QLinearGradient bg(0, 0, 0, height());
  bg.setColorAt(0.0, QColor("#0c0e12"));
  bg.setColorAt(1.0, QColor("#171a21"));
  p.fillRect(rect(), bg);

  // Glow behind the title
  QRadialGradient glow(width() / 2.0, m_title_rect.center().y(),
                       width() * 0.55);
  glow.setColorAt(0.0, QColor(214, 160, 40, 46));
  glow.setColorAt(1.0, QColor(214, 160, 40, 0));
  p.fillRect(rect(), glow);

  if (!m_title_scaled.isNull())
    p.drawPixmap(m_title_rect.topLeft(), m_title_scaled);
}

// The cover art title screen is laid out on a 520x800 design and scaled to the window.
// The art fills the top 520x736, the white flash of the intro sits at the point below.
static const qreal ART_HEIGHT = 736;
static const QPointF ART_FLASH(265, 104);
static const QColor ART_BACKGROUND(14, 16, 21);

// Intro timing in milliseconds
static const int INTRO_FLASH = 150;
static const int INTRO_ZOOM = 550;
static const int INTRO_REVEAL = 2250;
static const int INTRO_END = 2900;

static qreal smooth_step(qreal k)
{
  k = qBound<qreal>(0, k, 1);
  return k * k * (3 - 2 * k);
}

void UltaLobbyPanel::loadArt()
{
  const QString l_folder = get_ulta_builtin_path() + "lobby/";
  const QPixmap l_cover(l_folder + "cover.jpg");
  const QPixmap l_title(l_folder + "title.png");
  if (l_cover.isNull() || l_title.isNull())
    return;
  m_art_title = l_title;
  m_art.append(l_cover);
  while (m_art.last().width() > 800)
    m_art.append(m_art.last().scaledToWidth(m_art.last().width() / 2, Qt::SmoothTransformation));

  m_server_name->hide();
  const QString l_small = QStringLiteral(
      "QPushButton { color: #bec4cd; background: rgba(30, 34, 43, 230);"
      " border: 1px solid #3a404e; border-radius: 6px; padding: 0; }"
      "QPushButton:hover { color: #ffffff; border-color: #e0b441; }");
  for (QPushButton *b : {m_check, m_refresh, m_demos, m_options, m_about, m_quit}) {
    b->setFlat(false);
    b->setStyleSheet(l_small);
  }
  m_art_style = styleSheet() +
                "QWidget#ulta_update_card { background: rgba(34, 30, 20, 242); }"
                "QWidget#ulta_update_card[notice=\"true\"] { background: rgba(48, 24, 26, 242); }";
}

// Text is sized in pixels from the window, so it fits whatever the system text size is
static int art_text(qreal p_size, qreal k)
{
  return qMax(9, qRound(p_size * k));
}

// The smallest copy of the art that is at least this many pixels wide
const QPixmap &UltaLobbyPanel::artFor(qreal p_pixels) const
{
  int l_level = m_art.size() - 1;
  while (l_level > 0 && m_art.at(l_level).width() < p_pixels)
    --l_level;
  return m_art.at(l_level);
}

void UltaLobbyPanel::layoutArt()
{
  const qreal k = height() / qreal(artSize().height());
  const auto at = [k](qreal x, qreal y, qreal w, qreal h) {
    return QRect(qRound(x * k), qRound(y * k), qRound(w * k), qRound(h * k));
  };

  const qreal dpr = devicePixelRatioF();
  const QSize l_art_size(qRound(width() * dpr), qRound(ART_HEIGHT * k * dpr));
  if (m_art_still.size() != l_art_size) {
    m_art_still = artFor(l_art_size.width())
                      .scaled(l_art_size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    m_art_still.setDevicePixelRatio(dpr);
  }

  // A notice goes above Join and the title makes room for it
  const bool l_card = !m_update_card->isHidden();
  const QRect l_join = at(120, 664, 280, 52);
  const int l_card_height = 108;
  const int l_card_top = l_join.top() - l_card_height;
  const qreal l_title_width = (l_card ? 250 : 380) / 380.0 * 520;
  const qreal l_title_center = l_card ? l_card_top / k - 56 : 578;
  m_title_rect = at((520 - l_title_width) / 2, l_title_center - l_title_width * 340 / 520 / 2,
                    l_title_width, l_title_width * 340 / 520);

  // A radius larger than half the height would leave square corners on a small window
  const QString l_style =
      m_art_style +
      QStringLiteral("QPushButton#ulta_join { border-radius: %1px; font-size: %2px; font-weight: bold; }"
                     "QLabel#ulta_status, QLabel#ulta_version, QPushButton#ulta_small { font-size: %3px; }"
                     "QWidget#ulta_update_card QLabel, QWidget#ulta_update_card QPushButton { font-size: %4px; }")
          .arg(l_join.height() / 2)
          .arg(art_text(15, k))
          .arg(art_text(11, k))
          .arg(11); // the card keeps its height
  if (styleSheet() != l_style)
    setStyleSheet(l_style);
  m_join->setGeometry(l_join);
  m_status->setGeometry(at(0, 720, 520, 24));

  const int l_card_width = qMin(440, width() - 40);
  m_update_card->setGeometry((width() - l_card_width) / 2, l_card_top, l_card_width, l_card_height);
  m_update_title->setGeometry(14, 8, l_card_width - 28, 20);
  const int l_button_width = qMax(96, m_update_button->sizeHint().width() + 8);
  m_update_scroll->setGeometry(14, 30,
                               l_card_width - 28 - (m_update_button->isHidden() ? 0 : l_button_width + 14),
                               l_card_height - 42);
  m_update_button->setGeometry(l_card_width - 14 - l_button_width, 32, l_button_width, 28);
  m_update_bar->setGeometry(14, l_card_height - 14, l_card_width - 28, 6);

  QList<QPushButton *> l_buttons;
  for (QPushButton *b : {m_check, m_refresh, m_options, m_demos, m_about, m_quit}) {
    if (b != m_check || m_updates_enabled)
      l_buttons.append(b);
  }
  const qreal l_width = 70, l_gap = 8;
  qreal x = (520 - l_buttons.size() * l_width - (l_buttons.size() - 1) * l_gap) / 2;
  for (QPushButton *b : qAsConst(l_buttons)) {
    b->setGeometry(at(x, 749, l_width, 26));
    x += l_width + l_gap;
  }
  m_version->setGeometry(10, height() - 20, width() / 2, 18);
  if (m_intro_shield) {
    m_intro_shield->setGeometry(rect());
    m_intro_shield->raise();
  }
  update();
}

void UltaLobbyPanel::paintArt(QPainter &p)
{
  const qreal k = height() / qreal(artSize().height());
  const int t = m_intro_ms;
  const bool l_intro = t >= 0;

  qreal l_zoom = 1, l_art = 1, l_shade = 1, l_title = 1, l_flash = 0, l_radius = 0, l_rise = 0;
  if (l_intro) {
    if (t < INTRO_ZOOM) {
      const qreal i = smooth_step((t - INTRO_FLASH) / qreal(INTRO_ZOOM - INTRO_FLASH));
      l_zoom = 4;
      l_art = 0.25 * i;
      l_shade = 0;
      l_flash = i;
      l_radius = 20 + 70 * i;
    }
    else {
      const qreal n = qBound<qreal>(0, (t - INTRO_ZOOM) / qreal(INTRO_REVEAL - INTRO_ZOOM), 1);
      const qreal e = 1 - qPow(1 - n, 3);
      l_zoom = qPow(4, 1 - e);
      l_art = qMin<qreal>(1, 0.25 + n * 2.2);
      l_shade = smooth_step((n - 0.45) / 0.55);
      l_flash = qMax<qreal>(0, 1 - n * 1.7);
      l_radius = 90 + 220 * e;
    }
    l_title = smooth_step((t - INTRO_REVEAL) / qreal(INTRO_END - INTRO_REVEAL));
    l_rise = 14 * (1 - l_title);
  }

  p.fillRect(rect(), ART_BACKGROUND);
  const QRectF l_target(0, 0, width(), ART_HEIGHT * k);
  p.setOpacity(l_art);
  if (l_zoom <= 1.001) {
    p.drawPixmap(0, 0, m_art_still);
  }
  else {
    const QPixmap &l_source = artFor(width() * devicePixelRatioF() * l_zoom);
    const qreal f = l_source.width() / 520.0;
    const QRectF l_view(ART_FLASH.x() * (1 - 1 / l_zoom), ART_FLASH.y() * (1 - 1 / l_zoom),
                        520 / l_zoom, ART_HEIGHT / l_zoom);
    p.drawPixmap(l_target, l_source,
                 QRectF(l_view.x() * f, l_view.y() * f, l_view.width() * f, l_view.height() * f));
  }
  p.setOpacity(1);

  // The bottom edge of the art always fades into the background
  QColor l_clear = ART_BACKGROUND;
  l_clear.setAlpha(0);
  QLinearGradient l_feather(0, 630 * k, 0, 730 * k);
  l_feather.setColorAt(0, l_clear);
  l_feather.setColorAt(1, ART_BACKGROUND);
  p.fillRect(QRectF(0, 630 * k, width(), height() - 630 * k), l_feather);

  // Darkening behind the title and the buttons
  QColor l_dark = ART_BACKGROUND;
  l_dark.setAlpha(244);
  QLinearGradient l_bottom(0, 420 * k, 0, 730 * k);
  l_bottom.setColorAt(0, l_clear);
  l_bottom.setColorAt(0.74, l_dark);
  l_bottom.setColorAt(1, ART_BACKGROUND);
  p.setOpacity(l_shade);
  p.fillRect(QRectF(0, 420 * k, width(), height() - 420 * k), l_bottom);

  p.setOpacity(l_title);
  p.drawPixmap(QRectF(m_title_rect).translated(0, l_rise * k), m_art_title,
               QRectF(m_art_title.rect()));

  QFont l_font = font();
  l_font.setPixelSize(art_text(10, k));
  l_font.setBold(true);
  p.setFont(l_font);
  p.setPen(QColor(140, 146, 158));
  p.drawText(QRect(0, height() - 20, width() - 10, 18), Qt::AlignRight | Qt::AlignVCenter,
             tr("Art by @marilithcribaum"));
  p.setOpacity(1);

  if (l_flash > 0) {
    p.save();
    p.translate(ART_FLASH * k);
    p.scale(0.55, 1);
    const qreal r = l_radius * 1.5 * k;
    QRadialGradient l_light(0, 0, r);
    l_light.setColorAt(0, QColor(255, 255, 255, qRound(255 * l_flash)));
    l_light.setColorAt(0.35, QColor(255, 255, 255, qRound(215 * l_flash)));
    l_light.setColorAt(1, QColor(255, 255, 255, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(l_light);
    p.drawEllipse(QPointF(0, 0), r, r);
    p.restore();
  }
}

void UltaLobbyPanel::showEvent(QShowEvent *event)
{
  QWidget::showEvent(event);
  // Only the first time the client opens, not after leaving a server
  static bool s_played = false;
  if (hasArt() && !s_played) {
    s_played = true;
    startIntro();
  }
}

void UltaLobbyPanel::startIntro()
{
  m_intro_ms = 0;
  setControlsOpacity(0);
  m_intro_shield = new QWidget(this);
  m_intro_shield->setGeometry(rect());
  m_intro_shield->installEventFilter(this);
  m_intro_shield->show();
  m_intro_shield->raise();
  m_intro_timer = new QTimer(this);
  m_intro_timer->setTimerType(Qt::PreciseTimer);
  connect(m_intro_timer, &QTimer::timeout, this, &UltaLobbyPanel::stepIntro);
  m_intro_clock.start();
  m_intro_timer->start(16);
}

void UltaLobbyPanel::stepIntro()
{
  // Timed by the clock, a slow computer skips frames
  m_intro_ms = static_cast<int>(m_intro_clock.elapsed());
  if (m_intro_ms >= INTRO_END) {
    finishIntro();
    return;
  }
  if (m_intro_ms > INTRO_REVEAL)
    setControlsOpacity(smooth_step((m_intro_ms - INTRO_REVEAL) / qreal(INTRO_END - INTRO_REVEAL)));
  update();
}

void UltaLobbyPanel::finishIntro()
{
  if (m_intro_ms < 0)
    return;
  m_intro_ms = -1;
  m_intro_timer->stop();
  m_intro_timer->deleteLater();
  m_intro_timer = nullptr;
  m_intro_shield->hide();
  m_intro_shield->deleteLater();
  m_intro_shield = nullptr;
  setControlsOpacity(1);
  update();
}

void UltaLobbyPanel::setControlsOpacity(qreal p_opacity)
{
  const QList<QWidget *> l_controls{m_join,  m_status,  m_version, m_check, m_refresh,
                                    m_options, m_demos, m_about,   m_quit,  m_update_card};
  for (QWidget *i_widget : l_controls) {
    if (p_opacity >= 1) {
      i_widget->setGraphicsEffect(nullptr);
      continue;
    }
    auto *l_effect = qobject_cast<QGraphicsOpacityEffect *>(i_widget->graphicsEffect());
    if (!l_effect) {
      l_effect = new QGraphicsOpacityEffect(i_widget);
      i_widget->setGraphicsEffect(l_effect);
    }
    l_effect->setOpacity(p_opacity);
  }
}

bool UltaLobbyPanel::eventFilter(QObject *object, QEvent *event)
{
  if (object == m_intro_shield && event->type() == QEvent::MouseButtonRelease) {
    finishIntro();
    return true;
  }
  return QWidget::eventFilter(object, event);
}
