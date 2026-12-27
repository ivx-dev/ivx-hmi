#pragma once

#include "Car.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace ivx {

// Whether the car stands, asked of Theia's State Management twice a second (IVX-HMI 20.6). No answer, and any state
// that says nothing of the car, is Unknown. The process's mux runs before this. The one judge of parked in the car: IVI
// Core asks it so, and so does a plugin that needs it (the phone's pairing), never a reading of its own.
class CarWatch {
public:
    explicit CarWatch(std::function<void(CarState)> changed);  // on a thread of its own; at first it is Unknown
    // The same, and told too when State Management starts or stops answering: a plugin with a stand-in of its own
    // takes the stand-in's word only while nobody answers.
    explicit CarWatch(std::function<void(CarState, bool heard)> changed);
    ~CarWatch();                                               // waits for a question that is out: a second at most
    bool heard() const { return heard_; }                      // State Management answered the last question

private:
    CarWatch(std::function<void(CarState, bool)> changed, bool heardToo);
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::atomic<bool> heard_{false};
    std::thread thread_;
};

}  // namespace ivx
