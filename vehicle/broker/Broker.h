#pragma once

#include "Readings.h"

#include <functional>
#include <memory>
#include <string>

namespace ivx::vehicle {

// The one connection to the KUKSA Databroker, read only, on threads of its own. It subscribes, and asks once a second:
// a Databroker that hangs is silent in the stream. Every end of the stream is a loss, and it tries again twice a second.
class Broker {
public:
    struct To {
        std::string address;     // host:port
        std::string ca, name;    // the file of the certificate, and the name in it; no file: in the clear, for tests
        std::string token;       // the file of our token
    };
    using Log = std::function<void(const std::string&)>;

    Broker(To to, Log log);
    ~Broker();
    std::array<std::optional<Reading>, Rows.size()> now() const;  // in the order of Rows

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ivx::vehicle
