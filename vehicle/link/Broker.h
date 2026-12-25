#pragma once

#include "Conditions.h"
#include "Readings.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ivx::vehicle {

// A process's connection to the KUKSA Databroker, for the rows it is given and nothing else. It reads on threads of its own. It subscribes, and asks once a second:
// a Databroker that hangs is silent in the stream. Every end of the stream is a loss, and it tries again twice a second.
class Broker {
public:
    struct To {
        std::string address;     // host:port
        std::string ca, name;    // the file of the certificate, and the name in it; no file: in the clear, for tests
        std::string token;       // the file of our token
        std::string actuate;     // the file of the token that may ask for a setting; no file: nobody may
        // How the car is, asked anew for each setting that a condition holds for (Conditions.h), on the thread that sets: State
        // Management, half a second or so. None: it is never known, and those settings are refused.
        std::function<Car()> car{};
    };
    using Log = std::function<void(const std::string&)>;

    Broker(To to, std::vector<Row> rows, Log log);
    ~Broker();
    std::vector<std::optional<Reading>> now() const;  // in the order of the rows

    // Hands one setting to whoever provides it, and waits half a second at most for the Databroker. Taken is not done:
    // that is what now() says afterwards. Lost: nobody knows whether it was handed on, and it is not sent again.
    bool settable(size_t row) const;  // there is a token for it
    // Unavailable: nobody provides it, which only a request finds out. NotNow: refused by us, as the car is; the Databroker has heard
    // nothing of it.
    enum class Sent { Taken, ReadOnly, Unavailable, Lost, NotNow };
    Sent set(size_t row, float value) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ivx::vehicle
