#pragma once

#include "Audio.h"
#include "Capture.h"
#include <QJsonObject>
#include <QString>
#include <optional>

// The port's names and values (README.md): one JSON object per packet.
namespace ivx::audio::wire {

inline constexpr int Version = 1;
inline constexpr char Socket[] = "/run/ivx/audio.sock";
inline constexpr int MaxRequest = 4 * 1024, MaxEvent = 64 * 1024;

QString text(LeaseState);
QString text(Notice);
QString text(Reason);
QString text(Refusal);
QString text(Purpose);
std::optional<Purpose> purpose(const QString& text);
Reason reason(const QString& text);  // an unknown word: InvalidValue
std::optional<FocusMode> mode(const QString& text);
std::optional<Intent> intent(const QString& text);

// The whole state, for the System UI alone (who plays, the master control, L8's view).
QJsonObject encode(const Snapshot& snapshot);
QJsonObject encode(const CaptureState& state);
Snapshot decode(const QJsonObject& snapshot);

}  // namespace ivx::audio::wire
