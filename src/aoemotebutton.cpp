#include "aoemotebutton.h"
#include "file_functions.h"
#include "options.h"

// Unsharp mask: adds the difference to a 3x3 blur back to the image
static QImage sharpen_image(const QImage &p_image, double p_amount)
{
  QImage src = p_image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  QImage out = src;
  const int w = src.width();
  const int h = src.height();
  const double k = p_amount * 0.8;
  for (int y = 0; y < h; ++y) {
    const QRgb *row[3] = {
        reinterpret_cast<const QRgb *>(src.constScanLine(qMax(0, y - 1))),
        reinterpret_cast<const QRgb *>(src.constScanLine(y)),
        reinterpret_cast<const QRgb *>(src.constScanLine(qMin(h - 1, y + 1)))};
    QRgb *dst = reinterpret_cast<QRgb *>(out.scanLine(y));
    for (int x = 0; x < w; ++x) {
      const int xl = qMax(0, x - 1);
      const int xr = qMin(w - 1, x + 1);
      const int a = qAlpha(row[1][x]);
      int c[3];
      for (int ch = 0; ch < 3; ++ch) {
        auto get = [ch](QRgb v) { return ch == 0 ? qRed(v) : ch == 1 ? qGreen(v) : qBlue(v); };
        const int centre = get(row[1][x]);
        const int sum = get(row[0][xl]) + get(row[0][x]) + get(row[0][xr]) +
                        get(row[1][xl]) + centre + get(row[1][xr]) +
                        get(row[2][xl]) + get(row[2][x]) + get(row[2][xr]);
        const double blurred = sum / 9.0;
        c[ch] = qBound(0, int(centre + k * (centre - blurred) + 0.5), a);
      }
      dst[x] = qRgba(c[0], c[1], c[2], a);
    }
  }
  return out;
}

AOEmoteButton::AOEmoteButton(QWidget *p_parent, AOApplication *p_ao_app,
                             int p_x, int p_y, int p_w, int p_h)
    : QPushButton(p_parent)
{
  parent = p_parent;
  ao_app = p_ao_app;

  this->move(p_x, p_y);
  this->resize(p_w, p_h);

  ui_selected = new QLabel(this);
  ui_selected->resize(size());
  ui_selected->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_selected->hide();

  connect(this, &AOEmoteButton::clicked, this, &AOEmoteButton::on_clicked);
}

void AOEmoteButton::set_selected_image(QString p_image)
{
  if (file_exists(p_image)) {
    ui_selected->setStyleSheet("border-image: url(\"" + p_image + "\")");
  }
  else {
    ui_selected->setStyleSheet("background-color: rgba(0, 0, 0, 128)");
  }
}

void AOEmoteButton::set_image(QString p_image, QString p_emote_comment)
{
  QString tmp_p_image = p_image;

  if (file_exists(p_image)) {
    this->setText("");
    this->setStyleSheet(
        "QPushButton { border: none; padding: 0px; margin: 0px; }"
        "QToolTip { color: #000000; background-color: #ffffff; border: 0px; }");
    // Scale to device pixels so the icon stays sharp on high-DPI screens
    qreal dpr = devicePixelRatioF();
    QPixmap l_src(p_image);
    const QSize l_target = this->size() * dpr;
    const bool l_enlarged = !l_src.isNull() && l_target.width() > l_src.width();
    // Crisp: enlarge by a whole factor without blending, then shrink smoothly
    if (Options::getInstance().crispEmotes() && !l_src.isNull() &&
        l_target.width() > l_src.width()) {
      const int l_factor = (l_target.width() + l_src.width() - 1) / l_src.width();
      l_src = l_src.scaled(l_src.size() * l_factor, Qt::IgnoreAspectRatio,
                           Qt::FastTransformation);
    }
    QPixmap l_icon = l_src.scaled(l_target, Qt::IgnoreAspectRatio,
                                  Qt::SmoothTransformation);
    const int l_sharpen = Options::getInstance().emoteSharpen();
    // Only icons that are shown larger than their picture are sharpened
    if (l_sharpen > 0 && l_enlarged && !l_icon.isNull())
      l_icon = QPixmap::fromImage(sharpen_image(l_icon.toImage(), l_sharpen / 100.0));
    l_icon.setDevicePixelRatio(dpr);
    this->setIcon(l_icon);
    this->setIconSize(this->size());
  }
  else {
    this->setText(p_emote_comment);
    this->setStyleSheet("QPushButton { border-image: url(); }"
                        "QToolTip { background-image: url(); color: #000000; "
                        "background-color: #ffffff; border: 0px; }");
    this->setIcon(QIcon());
    this->setIconSize(this->size());
  }
}

void AOEmoteButton::set_char_image(QString p_char, int p_emote, bool on)
{
  QString emotion_number = QString::number(p_emote + 1);
  QStringList suffixes { "_off", "_on" };
  QStringList suffixedPaths;
  for (const QString &suffix : suffixes) {
    suffixedPaths.append(ao_app->get_image_suffix(ao_app->get_character_path(
        p_char, "emotions/button" + emotion_number + suffix)));
  }
  QString image = suffixedPaths[static_cast<int>(on)];

  QString emoteComment = ao_app->get_emote_comment(p_char, p_emote);
  if (on && !file_exists(suffixedPaths[1])) {;
    ui_selected->show();
    image = suffixedPaths[0];
  }
  else {
    ui_selected->hide();
  }

  set_image(image, emoteComment);
}

void AOEmoteButton::on_clicked() { emit emote_clicked(m_id); }

