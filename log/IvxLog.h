// IvxLog.h: a process's log, through Theia's logger (the owner, 28 December 2026: "every process logs through the log
// service"; a thin wrapper around Theia's process logger and nothing else). For the code around Theia's nodes: the System
// UI with IVI Core's nodes in it, and Nina's view (nina-qt). A node of Theia's has its logger already (set_logger).
//
//   ivx::log::start("system_ui");          // once, in main, before any node starts
//   ivx::log::say(ivx::log::Warn, "plugin %s: %s", name, why);   // what was written to stderr
//   qWarning() << ...; console.warn(...)   // Qt's and QML's messages: the same logger, at their level
//
// Where the program links Theia's runtime (IVX_LOG_THEIA, TheiaSink.cc): the logger is MakeLogger($THEIA_LOGGER, node), which the
// supervisor sets from the tree's "logger" (file:PATH, its limit after it), published as Theia's process logger, every
// line tagged [#node] as Theia's nodes tag theirs (plugins/common/lib/Log.hh). Without it (Nina Qt on a desktop): Theia's
// own stdio line on stderr, "[LEVEL] [#node] text". Nothing here writes a file of its own, keeps lines or formats more
// than the tag.
#pragma once

#include <QtGlobal>
#include <QMessageLogContext>
#include <QString>

#include <cstdarg>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace ivx::log {

enum Level { Trace, Debug, Info, Warn, Error };

// Where a line goes: Theia's logger, or (a test's) a sink of its own.
using Sink = std::function<void(Level, const std::string&)>;

#ifdef IVX_LOG_THEIA
std::function<void(int, const std::string&)> theiaSink(const std::string& node);   // TheiaSink.cc, with Theia's runtime
#endif

namespace detail {
inline Sink& sink() { static Sink s; return s; }
inline std::string& tag() { static std::string t; return t; }
inline const char* name(Level l) {
    static const char* const n[] = {"TRACE", "DEBUG", "INFO ", "WARN ", "ERROR"};
    return n[l];
}
inline void put(Level l, const std::string& text) {
    const std::string line = "[#" + tag() + "] " + text;
    if (const Sink& s = sink()) s(l, line);
    else std::fprintf(stderr, "[%s] %s\n", name(l), line.c_str());   // before start(): Theia's stdio line
}
inline Level of(QtMsgType t) {
    switch (t) {
    case QtDebugMsg: return Debug;
    case QtInfoMsg: return Info;
    case QtWarningMsg: return Warn;
    default: return Error;   // critical, fatal
    }
}
// noise: a line of Qt's own that tells nothing to mend: its font lookup saying, at info, that a font has no shaping
// tables for a script (Qt draws the words with another font all the same). Nina's view wrote 124 of them for one
// transcript in Devanagari letters (the car, 2026-12-29), one per font of the system.
inline bool noise(QtMsgType t, const QString& m) {
    return t == QtInfoMsg && m.startsWith(QLatin1String("OpenType support missing for "));
}
inline void qt(QtMsgType t, const QMessageLogContext& c, const QString& m) {
    if (noise(t, m)) return;
    // QML's console.* come with the file and line they were written at: kept, as Qt's own handler shows them
    std::string text = m.toStdString();
    if (c.file && *c.file && c.category && std::string(c.category) == "js")
        text = std::string(c.file) + ":" + std::to_string(c.line) + ": " + text;
    put(of(t), text);
    if (t == QtFatalMsg) std::abort();
}
}  // namespace detail

// The process's logger, tagged with its node's name; Qt's messages go to it. sink: a test's, else Theia's.
inline void start(const std::string& node, Sink sink = {}) {
    detail::tag() = node;
#ifdef IVX_LOG_THEIA
    if (!sink) sink = [theirs = theiaSink(node)](Level l, const std::string& line) { theirs(int(l), line); };
#endif
    detail::sink() = std::move(sink);
    qInstallMessageHandler(detail::qt);
}

inline void line(Level l, const std::string& text) { detail::put(l, text); }

// What was written to stderr: printf's words, one line (a trailing newline dropped).
inline void say(Level l, const char* format, ...) __attribute__((format(printf, 2, 3)));
inline void say(Level l, const char* format, ...) {
    char text[1024];
    va_list a;
    va_start(a, format);
    std::vsnprintf(text, sizeof text, format, a);
    va_end(a);
    std::string s(text);
    while (!s.empty() && s.back() == '\n') s.pop_back();
    detail::put(l, s);
}

}  // namespace ivx::log
