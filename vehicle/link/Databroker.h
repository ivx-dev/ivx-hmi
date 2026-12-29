#pragma once

// For tests: the KUKSA Databroker itself, on a socket file, and somebody who provides.
// It listens on a TCP port besides, to which nobody connects: any free one. On GitHub's runners the tests have one network,
// and 0.7.1 does not reuse an address, so with a fixed port two tests at once, or one just ended, stop it.

#include "kuksa/val/v2/val.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace test {

namespace kuksa_v2 = ::kuksa::val::v2;
using namespace std::chrono_literals;

struct Databroker {
    std::string program, data;  // data: the folder testdata
    std::string vss = data + "/vss.json";  // what the vehicle has; a plugin's test may have its own
    std::string folder = [] { char name[] = "/tmp/databroker-XXXXXX"; return std::string(::mkdtemp(name) ? name : ""); }();  // short: a socket's name is
    std::string file = folder + "/s";
    int pid = 0;
    bool open = false;  // it asks for no token

    std::string address() const { return "unix:" + file; }
    void start() {
        ::unlink(file.c_str());
        pid = ::fork();
        if (pid) return;
        ::prctl(PR_SET_PDEATHSIG, SIGKILL);  // it does not outlive a test that is killed
        execl(program.c_str(), program.c_str(), "--address", "127.0.0.1", "--port", "0", "--enable-unix-socket", "--unix-socket", file.c_str(),
              "--vss", vss.c_str(), "--jwt-public-key", (data + "/key.pub").c_str(), "--insecure",
              open ? "--disable-authorization" : nullptr, nullptr);
        std::_Exit(127);
    }
    // It takes connections. Its start is no measurement: only its end, or a limit below the minute that a small test has, stops
    // the wait. What it says is in the test's log.
    bool up() const {
        const auto channel = grpc::CreateChannel(address(), grpc::InsecureChannelCredentials());
        const auto until = std::chrono::steady_clock::now() + 45s;
        for (;;) {
            if (channel->WaitForConnected(std::chrono::system_clock::now() + 100ms)) return true;
            siginfo_t how{};
            const bool ended = ::waitid(P_PID, id_t(pid), &how, WEXITED | WNOHANG | WNOWAIT) != 0 || how.si_pid == pid;
            if (!ended && std::chrono::steady_clock::now() < until) continue;
            std::fprintf(stderr, "no Databroker: %s\n", ended ? "it has ended" : "not up after 45 s, still running");
            return false;
        }
    }
    void end(int signal) {
        if (pid <= 0) return;
        ::kill(pid, signal);
        ::waitpid(pid, nullptr, 0);
        pid = 0;
    }
    void hang() {  // from here on it answers nothing: the signal alone does not stop all its threads at once
        ::kill(pid, SIGSTOP);
        ::waitpid(pid, nullptr, WUNTRACED);
    }
    ~Databroker() {
        end(SIGKILL);
        ::unlink(file.c_str());
        ::rmdir(folder.c_str());
    }
};

struct Provider {
    const Databroker& to;
    std::string token;
    std::unique_ptr<kuksa_v2::VAL::Stub> stub = kuksa_v2::VAL::NewStub(grpc::CreateChannel(to.address(), grpc::InsecureChannelCredentials()));
    explicit Provider(const Databroker& d) : to(d) { std::ifstream file(to.data + "/provider.token"); std::getline(file, token); }
    bool put(const std::string& path, auto fill) {
        grpc::ClientContext context;
        context.AddMetadata("authorization", "Bearer " + token);
        context.set_deadline(std::chrono::system_clock::now() + 2s);
        context.set_wait_for_ready(true);
        kuksa_v2::PublishValueRequest request;
        request.mutable_signal_id()->set_path((path.rfind("Vehicle.", 0) == 0 ? "" : path.rfind("Seat.", 0) ? "Vehicle.Cabin.HVAC." : "Vehicle.Cabin.") + path);
        fill(*request.mutable_data_point());
        kuksa_v2::PublishValueResponse response;
        const auto status = stub->PublishValue(&context, request, &response);
        if (!status.ok()) std::fprintf(stderr, "%s: %s\n", path.c_str(), status.error_message().c_str());
        return status.ok();
    }
    bool number(const std::string& path, float v) { return put(path, [&](auto& p) { p.mutable_value()->set_float_(v); }); }
    bool fan(uint32_t v) { return put("Station.Row1.Driver.FanSpeed", [&](auto& p) { p.mutable_value()->set_uint32(v); }); }
    bool seat(const std::string& which, const std::string& v) { return put("Seat." + which + ".OccupancyStatus", [&](auto& p) { p.mutable_value()->set_string(v); }); }
    bool none(const std::string& path) { return put(path, [](auto&) {}); }
};

// The vehicle that carries out what is asked for, of the front seats' air if nothing else is said: it publishes the value,
// or does what `carry` says.
struct Carrier {
    Provider& provider;
    grpc::ClientContext context;
    std::unique_ptr<grpc::ClientReaderWriter<kuksa_v2::OpenProviderStreamRequest, kuksa_v2::OpenProviderStreamResponse>> stream;
    std::map<int32_t, std::string> paths;  // it asks by number
    std::thread thread;
    bool ready = false;
    std::atomic<int> actuated{0};  // what reached the vehicle to be carried out (INF-T13 counts it)
    std::atomic<bool> over{false};  // the Databroker has gone
    std::function<void(const std::string&, const kuksa_v2::Value&)> carry;

    explicit Carrier(Provider& p, std::vector<std::string> leaves = {"Station.Row1.Driver.Temperature", "Station.Row1.Passenger.Temperature", "Station.Row1.Driver.FanSpeed"},
                     std::function<void(const std::string&, const kuksa_v2::Value&)> how = {})
        : provider(p), carry(std::move(how)) {
        context.AddMetadata("authorization", "Bearer " + p.token);
        stream = p.stub->OpenProviderStream(&context);
        kuksa_v2::OpenProviderStreamRequest claim;
        for (const auto& leaf : leaves) {
            grpc::ClientContext one;
            one.AddMetadata("authorization", "Bearer " + p.token);
            kuksa_v2::ListMetadataRequest what;
            what.set_root((leaf.rfind("Vehicle.", 0) == 0 ? "" : "Vehicle.Cabin.HVAC.") + leaf);
            kuksa_v2::ListMetadataResponse is;
            if (p.stub->ListMetadata(&one, what, &is).ok() && is.metadata_size()) paths[is.metadata(0).id()] = leaf;
            claim.mutable_provide_actuation_request()->add_actuator_identifiers()->set_path(what.root());
        }
        kuksa_v2::OpenProviderStreamResponse answer;
        ready = stream->Write(claim) && stream->Read(&answer) && answer.has_provide_actuation_response();
        if (!ready) {
            std::fprintf(stderr, "the vehicle: %s\n", stream->Finish().error_message().c_str());
            return;
        }
        thread = std::thread([this] {
            for (kuksa_v2::OpenProviderStreamResponse m; stream->Read(&m);)
                for (const auto& one : m.batch_actuate_stream_request().actuate_requests()) {
                    ++actuated;
                    const auto& leaf = paths[one.signal_id().id()];
                    if (carry) carry(leaf, one.value());
                    else provider.put(leaf, [&](auto& point) { *point.mutable_value() = one.value(); });
                }
            over = true;
        });
    }
    ~Carrier() {
        if (!ready) return;
        context.TryCancel();
        thread.join();
        stream->Finish();
    }
};

}  // namespace test
