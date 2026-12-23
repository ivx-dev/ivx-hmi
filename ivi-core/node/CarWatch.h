#pragma once

#include "Car.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace ivx {

// Whether the car stands, asked of Theia's State Management twice a second (IVX-HMI 20.6). No answer, and any state
// that says nothing of the car, is Unknown. The process's mux runs before this.
class CarWatch {
public:
    explicit CarWatch(std::function<void(CarState)> changed);  // on a thread of its own; at first it is Unknown
    ~CarWatch();                                               // waits for a question that is out: a second at most

private:
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace ivx
