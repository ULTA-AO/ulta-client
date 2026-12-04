#ifndef ULTA_VERSION_H
#define ULTA_VERSION_H

// ULTA AO client version, set with -DULTA_VERSION=x.y.z in CMake.
#include <QString>

#ifndef ULTA_CLIENT_VERSION
#define ULTA_CLIENT_VERSION "1.0.0"
#endif

// Release label such as "Stable", set with -DULTA_CHANNEL
#ifndef ULTA_CHANNEL_NAME
#define ULTA_CHANNEL_NAME ""
#endif

// Newest theme marker version (ulta_theme.ini). Raise it when a new widget needs a theme position
inline constexpr int ULTA_THEME_VERSION = 1;

inline QString ulta_client_version()
{
  return QStringLiteral(ULTA_CLIENT_VERSION);
}

// The version as shown to players, update checks use the plain number
inline QString ulta_version_label()
{
  const QString l_channel = QStringLiteral(ULTA_CHANNEL_NAME);
  return l_channel.isEmpty() ? ulta_client_version() : ulta_client_version() + " " + l_channel;
}

#endif // ULTA_VERSION_H
