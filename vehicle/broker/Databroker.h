#pragma once

// For tests: the KUKSA Databroker itself, on a socket file, and somebody who provides.
// 0.7.1 does not reuse its TCP address, so ended in order with a client connected it can often not listen again there for a
// minute. Its port is given to it, and nobody connects to it.

#include "kuksa/val/v2/val.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace test {

namespace kuksa_v2 = ::kuksa::val::v2;
using namespace std::chrono_literals;

struct Databroker {
    std::string program, data;  // data: the folder testdata
    std::string folder = [] { char name[] = "/tmp/databroker-XXXXXX"; return std::string(::mkdtemp(name) ? name : ""); }();  // short: a socket's name is
    std::string file = folder + "/s";
    int pid = 0;

    std::string address() const { return "unix:" + file; }
    void start() {
        ::unlink(file.c_str());
        pid = ::fork();
        if (pid) return;
        execl(program.c_str(), program.c_str(), "--address", "127.0.0.1", "--port", "20012", "--enable-unix-socket", "--unix-socket", file.c_str(),
              "--vss", (data + "/vss.json").c_str(), "--jwt-public-key", (data + "/key.pub").c_str(), "--insecure", nullptr);
        std::_Exit(127);
    }
    void end(int signal) {
        if (pid <= 0) return;
        ::kill(pid, signal);
        ::waitpid(pid, nullptr, 0);
        pid = 0;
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
        request.mutable_signal_id()->set_path((path.rfind("Seat.", 0) ? "Vehicle.Cabin.HVAC." : "Vehicle.Cabin.") + path);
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

}  // namespace test
