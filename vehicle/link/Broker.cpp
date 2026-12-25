#include "Broker.h"

#include "kuksa/val/v2/val.grpc.pb.h"

#include <malloc.h>
#include <grpcpp/grpcpp.h>

#include <algorithm>
#include <atomic>
#include <charconv>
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

std::string text(const std::string& is) { return is; }
std::string text(bool is) { return is ? "true" : "false"; }
template <class Number> std::string text(Number is) {  // the shortest that reads back as the same number
    char out[32];
    return {out, std::to_chars(out, out + sizeof out, is).ptr};
}

// A list's words; of free text, one. Another type is no list.
std::optional<std::vector<std::string>> list(const kuksa::Value& v) {
    const auto all = [](const auto& array) {
        std::vector<std::string> out;
        for (const auto& one : array.values()) out.push_back(text(one));
        return out;
    };
    switch (v.typed_value_case()) {
        case kuksa::Value::kString: return {{v.string()}};
        case kuksa::Value::kStringArray: return all(v.string_array());
        case kuksa::Value::kBoolArray: return all(v.bool_array());
        case kuksa::Value::kInt32Array: return all(v.int32_array());
        case kuksa::Value::kInt64Array: return all(v.int64_array());
        case kuksa::Value::kUint32Array: return all(v.uint32_array());
        case kuksa::Value::kUint64Array: return all(v.uint64_array());
        case kuksa::Value::kFloatArray: return all(v.float_array());
        case kuksa::Value::kDoubleArray: return all(v.double_array());
        default: return std::nullopt;
    }
}

// Another kind than the row's is no number.
std::optional<double> number(const kuksa::Value& v, const Row& row) {
    const auto is = v.typed_value_case();
    switch (row.kind) {
        case Kind::Float:
            if (is == kuksa::Value::kFloat) return v.float_();
            if (is == kuksa::Value::kDouble) return v.double_();
            return std::nullopt;
        case Kind::Whole:
            if (is == kuksa::Value::kUint32) return double(v.uint32());
            if (is == kuksa::Value::kInt32) return double(v.int32());
            if (is == kuksa::Value::kUint64) return double(v.uint64());
            if (is == kuksa::Value::kInt64) return double(v.int64());
            return std::nullopt;
        case Kind::Switch: return is == kuksa::Value::kBool ? std::optional(double(v.bool_())) : std::nullopt;
        case Kind::List: {
            const auto words = list(v);
            return words ? std::optional(double(words->size())) : std::nullopt;
        }
        case Kind::Word: break;
    }
    const auto word = std::find(row.words.begin(), row.words.end(), v.string());
    return is == kuksa::Value::kString && word != row.words.end() ? std::optional(double(word - row.words.begin())) : std::nullopt;
}

// As the Databroker's catalogue has it: it takes no other type. False: this row's number is none of that type.
bool fill(kuksa::Value& v, const Row& row, kuksa::DataType type, float value) {
    const bool whole = row.kind == Kind::Whole;
    switch (type) {
        case kuksa::DATA_TYPE_BOOLEAN: return row.kind == Kind::Switch && (v.set_bool_(value != 0), true);
        case kuksa::DATA_TYPE_STRING: return row.kind == Kind::Word && (v.set_string(std::string(row.words.at(size_t(value)))), true);
        case kuksa::DATA_TYPE_FLOAT: return row.kind == Kind::Float && (v.set_float_(value), true);
        case kuksa::DATA_TYPE_DOUBLE: return row.kind == Kind::Float && (v.set_double_(value), true);
        case kuksa::DATA_TYPE_INT8:
        case kuksa::DATA_TYPE_INT16:
        case kuksa::DATA_TYPE_INT32: return whole && (v.set_int32(int32_t(value)), true);
        case kuksa::DATA_TYPE_INT64: return whole && (v.set_int64(int64_t(value)), true);
        case kuksa::DATA_TYPE_UINT8:
        case kuksa::DATA_TYPE_UINT16:
        case kuksa::DATA_TYPE_UINT32: return whole && value >= 0 && (v.set_uint32(uint32_t(value)), true);
        case kuksa::DATA_TYPE_UINT64: return whole && value >= 0 && (v.set_uint64(uint64_t(value)), true);
        default: return false;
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
                const auto& value = entry->second.value();
                auto words = rows()[i].kind == Kind::List ? list(value) : std::nullopt;
                readings.take(i, number(value, rows()[i]), at.seconds() * 1000000000 + at.nanos(), boot(), std::move(words).value_or(std::vector<std::string>{}));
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
    if (conditions::of(is.path) && conditions::refused(is, value, impl_->to.car ? impl_->to.car() : Car::Unknown)) {
        impl_->log(std::string(is.path) + " was not asked for: not as the car is now");
        return Sent::NotNow;
    }
    const auto stub = kuksa::VAL::NewStub(impl_->connect());  // gRPC gives the connection that there is
    const auto until = std::chrono::system_clock::now() + 500ms;
    const auto begin = [&](grpc::ClientContext& context) {
        context.AddMetadata("authorization", "Bearer " + token);
        context.set_deadline(until);
    };
    grpc::Status status;
    kuksa::ActuateRequest request;
    {   // Which type it has there, each time: an update may have brought another catalogue.
        grpc::ClientContext context;
        begin(context);
        kuksa::ListMetadataRequest what;
        what.set_root(std::string(is.path));
        kuksa::ListMetadataResponse answer;
        status = stub->ListMetadata(&context, what, &answer);
        if (status.ok() && (answer.metadata_size() != 1 || !fill(*request.mutable_value(), is, answer.metadata(0).data_type(), value)))
            status = {grpc::StatusCode::INVALID_ARGUMENT, "the catalogue has another type for it"};
    }
    if (status.ok()) {
        grpc::ClientContext context;
        begin(context);
        request.mutable_signal_id()->set_path(std::string(is.path));
        kuksa::ActuateResponse response;
        status = stub->Actuate(&context, request, &response);
    }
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
