// tst_log: ivx-hmi log/IvxLog.h, the wrapper around Theia's logger that a process of Qt's logs through (#14): Qt's and
// QML's messages and its own words go to one sink, at their levels, each line tagged with the process's node name.
#include "IvxLog.h"
#include <QJSEngine>
#include <QtTest>
#include <utility>
#include <vector>

class TestLog : public QObject {
  Q_OBJECT
  std::vector<std::pair<int, std::string>> got;

private slots:
  void init() {
    got.clear();
    ivx::log::start("nina_view", [this](ivx::log::Level l, const std::string &line) { got.emplace_back(l, line); });
  }
  void cleanup() { qInstallMessageHandler(nullptr); }

  void qtMessagesGoToTheSinkAtTheirLevelTagged() {
    qDebug("a debug word");
    qInfo("an info word");
    qWarning("a warning word");
    qCritical("a critical word");
    QCOMPARE(got.size(), size_t(4));
    QCOMPARE(got[0], std::make_pair(int(ivx::log::Debug), std::string("[#nina_view] a debug word")));
    QCOMPARE(got[1], std::make_pair(int(ivx::log::Info), std::string("[#nina_view] an info word")));
    QCOMPARE(got[2], std::make_pair(int(ivx::log::Warn), std::string("[#nina_view] a warning word")));
    QCOMPARE(got[3], std::make_pair(int(ivx::log::Error), std::string("[#nina_view] a critical word")));
  }
  // Qt's font lookup saying a font has no shaping tables for a script is no line of the log; a warning of the same
  // words, or any other info, still is (CONTROL)
  void qtsFontLookupNoiseIsNotWritten() {
    qInfo("OpenType support missing for \"Roboto Flex\", script 11");
    qInfo("OpenType support missing for \"\", script 11");
    QCOMPARE(got.size(), size_t(0));
    qWarning("OpenType support missing for \"Roboto Flex\", script 11");
    qInfo("a font was loaded");
    QCOMPARE(got.size(), size_t(2));
  }
  void qmlConsoleGoesTooWithWhereItWasWritten() {
    QJSEngine js;
    js.installExtensions(QJSEngine::ConsoleExtension);
    js.evaluate("console.warn('from a page')", "Chat.qml", 7);
    QCOMPARE(got.size(), size_t(1));
    QCOMPARE(got[0].first, int(ivx::log::Warn));
    QVERIFY2(got[0].second.rfind("[#nina_view] ", 0) == 0 && got[0].second.find("from a page") != std::string::npos, got[0].second.c_str());
  }
  void sayIsOneLineAtItsLevel() {
    ivx::log::say(ivx::log::Warn, "plugin %s: %d ms\n", "radio", 12);
    QCOMPARE(got.size(), size_t(1));
    QCOMPARE(got[0], std::make_pair(int(ivx::log::Warn), std::string("[#nina_view] plugin radio: 12 ms")));
  }
  // CONTROL: without a sink (a build without Theia's runtime) a line is Theia's stdio one, nothing kept here
  void withoutASinkTheiasStdioLine() {
    ivx::log::start("nina_view", {});
#ifdef IVX_LOG_THEIA
    QSKIP("this build has Theia's runtime: its logger is the sink");
#endif
    qWarning("to stderr");
    QCOMPARE(got.size(), size_t(0));
  }
};

QTEST_GUILESS_MAIN(TestLog)
#include "tst_log.moc"
