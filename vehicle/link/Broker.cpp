#include "Broker.h"

#include "kuksa/val/v2/val.grpc.pb.h"

#include <malloc.h>
#include <grpcpp/grpcpp.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include <vector>

namespace ivx::vehicle {

namespace kuksa = ::kuksa::val::v2;
using namespace std::chrono_literals;

namespace {

uint64_t boot() {
    timespec t{};
    clock_gettime(CLOCK_BOOTTIME, &t);
    return uint64_t(t.tv_sec) * 1000 + uint64_t(t.tv_nsec) / 1000000;
}

std::string content(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    std::string all{std::istreambuf_iterator<char>(file), {}};
    while (!all.empty() && (all.back() == '\n' || all.back() == ' ')) all.pop_back();
    return all;
}

// Another type than the catalogue's is no number.
std::optional<float> number(const kuksa::Datapoint& point, const Row& row) {
    const auto& v = point.value();
    const auto is = v.typed_value_case();
    switch (row.kind) {
        case Kind::Float: return is == kuksa::Value::kFloat ? std::optional(v.float_()) : std::nullopt;
        case Kind::Whole: return is == kuksa::Value::kUint32 ? std::optional(float(v.uint32())) : std::nullopt;
        case Kind::Switch: return is == kuksa::Value::kBool ? std::optional(float(v.bool_())) : std::nullopt;
        case Kind::List: return is == kuksa::Value::kStringArray ? std::optional(float(v.string_array().values_size())) : std::nullopt;
        case Kind::Word: break;
    }
    const auto word = std::find(row.words.begin(), row.words.end(), v.string());
    return is == kuksa::Value::kString && word != row.words.end() ? std::optional(float(word - row.words.begin())) : std::nullopt;
}

std::vector<std::string> list(const kuksa::Datapoint& point, const Row& row) {
    if (row.kind != Kind::List || !point.value().has_string_array()) return {};
    const auto& all = point.value().string_array().values();
    return {all.begin(), all.end()};
}

void fill(kuksa::Value& v, const Row& row, float value) {
    switch (row.kind) {
        case Kind::Float: return v.set_float_(value);
        case Kind::Whole: return v.set_uint32(uint32_t(value));
        case Kind::Switch: return v.set_bool_(value != 0);
        case Kind::List: return;  // nobody sets one
        case Kind::Word: return v.set_string(std::string(row.words.at(size_t(value))));
    }
}

}  // namespace

struct Broker::Impl {
    To to;
    Log log;
    mutable std::mutex mutex;
    std::condition_variable wake;
    Readings readings;                     // under the mutex but for its rows, which stay; as the next two
    bool stopping = false;
    grpc::ClientContext* reading = nullptr;  // the call that is waiting, to be cancelled
    std::string said;
    std::thread thread;

    Impl(To t, std::vector<Row> rows, Log l) : to(std::move(t)), log(std::move(l)), readings(std::move(rows), boot()), thread([this] { run(); }) {}
    const std::vector<Row>& rows() const { return readings.rows(); }
    ~Impl() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
            if (reading) reading->TryCancel();
        }
        wake.notify_all();
        thread.join();
    }

    void say(const std::string& words) {  // a change only: it tries twice a second
        if (words != said) log(words);
        said = words;
    }
    bool pause(std::chrono::milliseconds time) {  // false: it is over
        std::unique_lock lock(mutex);
        return !wake.wait_for(lock, time, [this] { return stopping; });
    }

    void run() {
        do session();
        while (pause(500ms));
    }

    std::shared_ptr<grpc::Channel> connect() const {
        if (to.ca.empty()) return grpc::CreateChannel(to.address, grpc::InsecureChannelCredentials());
        grpc::SslCredentialsOptions ssl;
        ssl.pem_root_certs = content(to.ca);
        grpc::ChannelArguments args;
        if (!to.name.empty()) args.SetSslTargetNameOverride(to.name);
        return grpc::CreateCustomChannel(to.address, grpc::SslCredentials(ssl), args);
    }

    grpc::Status ask(kuksa::VAL::Stub& stub, const std::string& token, std::string_view path) {
        grpc::ClientContext context;
        if (!token.empty()) context.AddMetadata("authorization", "Bearer " + token);
        context.set_deadline(std::chrono::system_clock::now() + 500ms);
        kuksa::GetValueRequest request;
        request.mutable_signal_id()->set_path(std::string(path));
        kuksa::GetValueResponse response;
        return stub.GetValue(&context, request, &response);
    }

    void session() {
        const auto token = content(to.token);  // read anew: an update may have brought another
        const auto stub = kuksa::VAL::NewStub(connect());
        // Each path by itself first: one that is refused must not cost the others.
        kuksa::SubscribeRequest request;  // buffer_size 0: the newest of a state is enough
        std::string refused;
        for (const auto& row : rows()) {
            const auto status = ask(*stub, token, row.path);
            if (status.ok()) request.add_signal_paths(std::string(row.path));
            else if (status.error_code() == grpc::StatusCode::PERMISSION_DENIED || status.error_code() == grpc::StatusCode::NOT_FOUND)
                refused += " " + std::string(row.path) + (status.error_code() == grpc::StatusCode::NOT_FOUND ? " (unknown)" : " (denied)");
            else return say("Databroker " + to.address + ": " + status.error_message());
        }
        if (request.signal_paths().empty()) return say("Databroker " + to.address + ": nothing may be read:" + refused);

        grpc::ClientContext context;
        if (!token.empty()) context.AddMetadata("authorization", "Bearer " + token);
        {
            std::lock_guard lock(mutex);
            if (stopping) return;
            reading = &context;
        }
        const auto stream = stub->Subscribe(&context, request);
        std::atomic<bool> over = false;
        std::thread asker([&] {  // does it still answer?
            while (!over && pause(1000ms))
                if (!over && !ask(*stub, token, request.signal_paths(0)).ok()) return context.TryCancel();
        });
        say("Databroker " + to.address + ": reading " + std::to_string(request.signal_paths_size()) + " of " + std::to_string(rows().size()) +
            (refused.empty() ? "" : "; not" + refused));
        for (kuksa::SubscribeResponse response; stream->Read(&response);) {
            std::lock_guard lock(mutex);
            for (size_t i = 0; i < rows().size(); ++i) {
                const auto entry = response.entries().find(std::string(rows()[i].path));
                if (entry == response.entries().end()) continue;
                const auto& at = entry->second.timestamp();
                readings.take(i, number(entry->second, rows()[i]), at.seconds() * 1000000000 + at.nanos(), boot(), list(entry->second, rows()[i]));
            }
        }
        {
            std::lock_guard lock(mutex);
            reading = nullptr;
            readings.restart();  // at once: what it said is over, whatever the asker still waits for
        }
        over = true;
        const auto status = stream->Finish();
        asker.join();
        say("Databroker " + to.address + ": lost" + (status.ok() ? "" : ": " + status.error_message()));
    }
};

// Theia's supervisor gives a process 1 GiB of addresses. gRPC has a thread for each core and more, and malloc reserves 64 MiB
// for each: with 32 cores 2.8 GiB, and the process ends at its next thread. With two arenas it is 0.4.
Broker::Broker(To to, std::vector<Row> rows, Log log)
    : impl_((::mallopt(M_ARENA_MAX, 2), std::make_unique<Impl>(std::move(to), std::move(rows), std::move(log)))) {}
Broker::~Broker() = default;

std::vector<std::optional<Reading>> Broker::now() const {
    std::vector<std::optional<Reading>> out(impl_->rows().size());
    std::lock_guard lock(impl_->mutex);
    for (size_t i = 0; i < out.size(); ++i) out[i] = impl_->readings.at(i, boot());
    return out;
}

bool Broker::settable(size_t row) const { return impl_->rows().at(row).settable && !content(impl_->to.actuate).empty(); }

Broker::Sent Broker::set(size_t row, float value) const {
    const auto token = content(impl_->to.actuate);
    const auto& is = impl_->rows().at(row);
    if (!is.settable || is.kind == Kind::List || token.empty()) return Sent::ReadOnly;
    if (!(value >= is.low && value <= is.high)) return Sent::Unavailable;  // what it would not be read as, nobody is asked for
    const auto stub = kuksa::VAL::NewStub(impl_->connect());  // gRPC gives the connection that there is
    grpc::ClientContext context;
    context.AddMetadata("authorization", "Bearer " + token);
    context.set_deadline(std::chrono::system_clock::now() + 500ms);
    kuksa::ActuateRequest request;
    request.mutable_signal_id()->set_path(std::string(is.path));
    fill(*request.mutable_value(), is, value);
    kuksa::ActuateResponse response;
    const auto status = stub->Actuate(&context, request, &response);
    if (status.ok()) return Sent::Taken;
    impl_->log("Databroker " + impl_->to.address + ": " + std::string(is.path) + " was not taken: " + status.error_message());
    switch (status.error_code()) {
        case grpc::StatusCode::PERMISSION_DENIED:
        case grpc::StatusCode::UNAUTHENTICATED: return Sent::ReadOnly;
        case grpc::StatusCode::DEADLINE_EXCEEDED:
        case grpc::StatusCode::CANCELLED:
        case grpc::StatusCode::DATA_LOSS: return Sent::Lost;
        default: return Sent::Unavailable;
    }
}

}  // namespace ivx::vehicle
