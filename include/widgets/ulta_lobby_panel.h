#ifndef ULTA_LOBBY_PANEL_H
#define ULTA_LOBBY_PANEL_H

// Minimal lobby for the locked build, covers the stock lobby form

#include <QElapsedTimer>
#include <QPixmap>
#include <QVector>
#include <QWidget>

class QLabel;
class QScrollArea;
class QProgressBar;
class QPushButton;
class QTimer;

class UltaLobbyPanel : public QWidget {
  Q_OBJECT

public:
  enum State { Offline, Connecting, Online };

  explicit UltaLobbyPanel(const QString &p_server_name, QWidget *parent);
  void setStatus(const QString &p_text, State p_state);
  void setJoinEnabled(bool p_enabled);
  void setVersion(const QString &p_text);
  // Update card above the footer
  void showUpdate(const QString &p_version, const QString &p_notes, bool p_required = false);
  // A required update keeps Join off
  void setJoinLocked(bool p_locked);
  void setUpdateProgress(int p_percent);
  // Same as pressing "Update now"
  void beginUpdate();
  void showUpdateError(const QString &p_text);
  // Message in the update card, hides itself after a while
  void showUpdateMessage(const QString &p_title, const QString &p_text, int p_hide_ms = 6000);
  // Show the Updates button
  void setUpdatesEnabled(bool p_enabled);
  // Red card for a reason the player can't join; the button is optional
  void showNotice(const QString &p_title, const QString &p_text, const QString &p_action = QString(), int p_kind = 0);
  void clearNotice();
  QString noticeText() const;
  // Cover art title screen, used when the art files are bundled
  bool hasArt() const { return !m_art.isEmpty(); }
  static QSize artSize() { return QSize(520, 800); }

signals:
  void joinClicked();
  void refreshClicked();
  void updateClicked();
  void checkUpdatesClicked();
  void optionsClicked();
  void demosClicked();
  void aboutClicked();
  void quitClicked();
  void noticeActionClicked(int p_kind);

protected:
  void paintEvent(QPaintEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  void showEvent(QShowEvent *event) override;
  bool eventFilter(QObject *object, QEvent *event) override;

private:
  QPixmap m_title;
  QPixmap m_title_scaled; // m_title scaled once to the size it is drawn at
  QLabel *m_server_name;
  QLabel *m_status;
  QLabel *m_version;
  QPushButton *m_join;
  QPushButton *m_check;
  QPushButton *m_refresh;
  QPushButton *m_options;
  QPushButton *m_demos;
  QPushButton *m_about;
  QPushButton *m_quit;
  QRect m_title_rect;
  bool m_updates_enabled = false;
  bool m_join_wanted = false;
  bool m_join_locked = false;
  bool m_notice_mode = false;
  int m_notice_kind = 0;
  void setCardRed(bool p_red);
  QWidget *m_update_card;
  QLabel *m_update_title;
  QLabel *m_update_notes;
  QScrollArea *m_update_scroll;
  QPushButton *m_update_button;
  QProgressBar *m_update_bar;
  void layoutChildren();

  QVector<QPixmap> m_art; // full size first, then smaller copies for smooth scaling
  QPixmap m_art_still;    // the art at the size it rests at
  QPixmap m_art_title;
  QString m_art_style;    // style sheet without the sizes that follow the window
  QTimer *m_intro_timer = nullptr;
  QElapsedTimer m_intro_clock;
  QWidget *m_intro_shield = nullptr; // takes the click that skips the intro
  int m_intro_ms = -1;               // time into the intro, -1 when it is not running
  void loadArt();
  const QPixmap &artFor(qreal p_pixels) const;
  void layoutArt();
  void paintArt(class QPainter &p);
  void startIntro();
  void stepIntro();
  void finishIntro();
  void setControlsOpacity(qreal p_opacity);
};

#endif // ULTA_LOBBY_PANEL_H
