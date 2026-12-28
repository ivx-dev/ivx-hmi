// TheiaSink.cc: IvxLog.h's lines into Theia's logger, MakeLogger($THEIA_LOGGER, node), published as the process's logger.
// Linked where Theia's runtime is (core_node; with IVX_LOG_THEIA in IvxLog.h), so that a program of Qt's needs none of Theia's headers.
#include "Logger.hh"

#include <cstdlib>
#include <functional>
#include <memory>
#include <string>

namespace ivx::log {

// level: IvxLog.h's, Trace 0 to Error 4
std::function<void(int, const std::string&)> theiaSink(const std::string& node) {
    const char* spec = std::getenv("THEIA_LOGGER");
    std::shared_ptr<::theia::runtime::Logger> theirs = ::theia::runtime::MakeLogger(spec ? spec : "", node);
    if (const char* level = std::getenv("THEIA_LOG_LEVEL")) theirs->set_level(::theia::runtime::parse_log_level(level));
    ::theia::runtime::set_process_logger(theirs);
    return [theirs](int l, const std::string& line) {
        static const ::theia::runtime::LogLevel to[] = {::theia::runtime::LogLevel::Trace, ::theia::runtime::LogLevel::Debug,
            ::theia::runtime::LogLevel::Info, ::theia::runtime::LogLevel::Warn, ::theia::runtime::LogLevel::Error};
        if (l >= 0 && l <= 4 && theirs->enabled(to[l])) theirs->log(to[l], line);
    };
}

}  // namespace ivx::log
