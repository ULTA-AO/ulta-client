#ifndef AOMUSICPLAYER_H
#define AOMUSICPLAYER_H
#include "aoapplication.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QWidget>
#include <atomic>
#include <string.h>
#include <QFuture>
#include <QFutureWatcher>

// When a song change arrived, so every client can start a stream at the same
// moment. Left empty it starts as soon as it is loaded
struct StreamStart {
  QElapsedTimer since;
  unsigned ticket = 0;
};

class AOMusicPlayer {
public:
  AOMusicPlayer(QWidget *parent, AOApplication *p_ao_app);
  virtual ~AOMusicPlayer();
  void set_volume(int p_value, int channel = -1);
  void set_looping(bool loop_song, int channel = 0);
  void set_muted(bool toggle);
  // Rebuild the audio engine on the default output and resume the music
  void reload_device();
  // Called for each song change, a newer one cancels a stream still waiting
  StreamStart new_request(int channel);

  const int m_channelmax = 4;

  QFutureWatcher<QString> music_watcher;

public slots:
  QString play(QString p_song, int channel = 0, bool loop = false,
            int effect_flags = 0, StreamStart start = StreamStart());
  void stop(int channel = 0);

private:
  QWidget *m_parent;
  AOApplication *ao_app;

  std::atomic<unsigned> m_ticket[4] = {{0}, {0}, {0}, {0}};
  std::atomic<unsigned> m_device_generation{0};
  std::atomic<int> m_waiting{0};
  std::atomic<bool> m_closing{false};

  bool m_muted = false;
  int m_volume[4] = {0, 0, 0, 0};

  // Channel 0 = music
  // Channel 1 = ambience
  // Channel 2 = extra
  // Channel 3 = extra
  HSTREAM m_stream_list[4];
  QString m_last_song[4]; // what each channel was last told to play
  bool m_last_loop[4] = {false, false, false, false};
  HSYNC loop_sync[4];

  /**
   * @brief The starting sample of the AB-Loop.
   */
  unsigned int loop_start[4] = {0, 0, 0, 0};

  /**
   * @brief The end sample of the AB-Loop.
   */
  unsigned int loop_end[4] = {0, 0, 0, 0};
};

#endif // AOMUSICPLAYER_H
