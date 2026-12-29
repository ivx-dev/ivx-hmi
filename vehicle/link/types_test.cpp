// Is there a type of signal that the link does not read?   types_test DATABROKER TESTDATA [CATALOGUE.json]
// Without a catalogue: one of its own with each type that the Databroker's interface has, so that no car's has another.
#include "Broker.h"
#include "Databroker.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

using namespace std::chrono_literals;
using ivx::vehicle::Kind;
namespace kuksa_v2 = ::kuksa::val::v2;

static test::Databroker* databroker = nullptr;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (databroker) databroker->end(SIGKILL); std::_Exit(1); } } while (0)

// The catalogue's word for a type: DATA_TYPE_UINT8_ARRAY is uint8[]. The Databroker reads no timestamp from a catalogue.
static std::vector<std::string> datatypes() {
    std::vector<std::string> out;
    const auto* all = kuksa_v2::DataType_descriptor();
    for (int i = 0; i < all->value_count(); ++i) {
        std::string name = std::string(all->value(i)->name()).substr(10), word;
        if (name == "UNSPECIFIED" || name.rfind("TIMESTAMP", 0) == 0) continue;
        const bool array = name.size() > 6 && name.substr(name.size() - 6) == "_ARRAY";
        if (array) name.resize(name.size() - 6);
        for (const char c : name) word += char(std::tolower(c));
        out.push_back(word + (array ? "[]" : ""));
    }
    return out;
}

struct Case {
    kuksa_v2::Value value;       // a value of that type
    Kind kind;
    double number;               // what a reading of it is
    std::vector<std::string> list{};
};

static const std::string& word(const kuksa_v2::Metadata& is) {
    const auto& all = is.allowed_values().string_array();
    return all.values(all.values_size() - 1);
}

// Values that a wrong reader would get wrong: below zero where there is a sign, and off zero.
static std::optional<Case> of(const kuksa_v2::Metadata& is) {
    kuksa_v2::Value v;
    const auto low = [&](auto one, bool has, auto limit) { return has && limit > one ? decltype(one)(limit) : one; };
    const auto high = [&](auto one, bool has, auto limit) { return has && limit < one ? decltype(one)(limit) : one; };
    const auto fit = [&](auto one, auto get) { return high(low(one, is.has_min(), get(is.min())), is.has_max(), get(is.max())); };
    switch (is.data_type()) {
        case kuksa_v2::DATA_TYPE_STRING:
            if (is.has_allowed_values()) return v.set_string(word(is)), Case{v, Kind::Word, 0};
            return v.set_string("#ff8800 warm"), Case{v, Kind::List, 1, {"#ff8800 warm"}};
        case kuksa_v2::DATA_TYPE_BOOLEAN: return v.set_bool_(true), Case{v, Kind::Switch, 1};
        case kuksa_v2::DATA_TYPE_INT8:
        case kuksa_v2::DATA_TYPE_INT16:
        case kuksa_v2::DATA_TYPE_INT32: {
            const auto n = fit(int32_t(-3), [](const auto& l) { return l.int32(); });
            return v.set_int32(n), Case{v, Kind::Whole, double(n)};
        }
        case kuksa_v2::DATA_TYPE_INT64: {
            const auto n = fit(int64_t(-5000000001), [](const auto& l) { return l.int64(); });
            return v.set_int64(n), Case{v, Kind::Whole, double(n)};
        }
        case kuksa_v2::DATA_TYPE_UINT8:
        case kuksa_v2::DATA_TYPE_UINT16:
        case kuksa_v2::DATA_TYPE_UINT32: {
            const auto n = fit(uint32_t(7), [](const auto& l) { return l.uint32(); });
            return v.set_uint32(n), Case{v, Kind::Whole, double(n)};
        }
        case kuksa_v2::DATA_TYPE_UINT64: {
            const auto n = fit(uint64_t(5000000001), [](const auto& l) { return l.uint64(); });
            return v.set_uint64(n), Case{v, Kind::Whole, double(n)};
        }
        case kuksa_v2::DATA_TYPE_FLOAT: {
            const auto n = fit(-1.5f, [](const auto& l) { return l.float_(); });
            return v.set_float_(n), Case{v, Kind::Float, n};
        }
        case kuksa_v2::DATA_TYPE_DOUBLE: {
            const auto n = fit(-2.123456789012, [](const auto& l) { return l.double_(); });
            return v.set_double_(n), Case{v, Kind::Float, n};
        }
        case kuksa_v2::DATA_TYPE_STRING_ARRAY: {
            const std::string one = is.has_allowed_values() ? word(is) : "C0101 x";
            return v.mutable_string_array()->add_values(one), Case{v, Kind::List, 1, {one}};
        }
        case kuksa_v2::DATA_TYPE_BOOLEAN_ARRAY:
            v.mutable_bool_array()->add_values(true), v.mutable_bool_array()->add_values(false);
            return Case{v, Kind::List, 2, {"true", "false"}};
        case kuksa_v2::DATA_TYPE_INT8_ARRAY:
        case kuksa_v2::DATA_TYPE_INT16_ARRAY:
        case kuksa_v2::DATA_TYPE_INT32_ARRAY:
            v.mutable_int32_array()->add_values(-3), v.mutable_int32_array()->add_values(4);
            return Case{v, Kind::List, 2, {"-3", "4"}};
        case kuksa_v2::DATA_TYPE_INT64_ARRAY: return v.mutable_int64_array()->add_values(-5000000001), Case{v, Kind::List, 1, {"-5000000001"}};
        case kuksa_v2::DATA_TYPE_UINT8_ARRAY:
        case kuksa_v2::DATA_TYPE_UINT16_ARRAY:
        case kuksa_v2::DATA_TYPE_UINT32_ARRAY:
            v.mutable_uint32_array()->add_values(2), v.mutable_uint32_array()->add_values(4);
            return Case{v, Kind::List, 2, {"2", "4"}};
        case kuksa_v2::DATA_TYPE_UINT64_ARRAY: return v.mutable_uint64_array()->add_values(5000000001), Case{v, Kind::List, 1, {"5000000001"}};
        case kuksa_v2::DATA_TYPE_FLOAT_ARRAY: return v.mutable_float_array()->add_values(3.65f), Case{v, Kind::List, 1, {"3.65"}};
        case kuksa_v2::DATA_TYPE_DOUBLE_ARRAY: return v.mutable_double_array()->add_values(-44.4267674), Case{v, Kind::List, 1, {"-44.4267674"}};
        default: return std::nullopt;
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    test::Databroker itself{argv[1], argv[2]};
    databroker = &itself;
    databroker->open = true;
    const auto types = datatypes();
    const std::string Root = "Vehicle.Cabin.HVAC.";  // where test::Carrier looks
    if (argc > 3) databroker->vss = argv[3];
    else {
        databroker->vss = databroker->folder + "/vss.json";
        std::ofstream file(databroker->vss);
        file << R"({"Vehicle":{"type":"branch","description":"","children":{"Cabin":{"type":"branch","description":"","children":{"HVAC":{"type":"branch","description":"","children":{)";
        for (size_t i = 0; i < types.size(); ++i)
            file << (i ? "," : "") << "\"T" << i << R"(":{"type":"actuator","description":"","datatype":")" << types[i] << "\"}";
        file << "}}}}}}}";
    }
    databroker->start();
    CHECK(databroker->up());
    test::Provider provider(*databroker);

    kuksa_v2::ListMetadataResponse catalogue;
    {
        grpc::ClientContext context;
        context.set_wait_for_ready(true);
        context.set_deadline(std::chrono::system_clock::now() + 5s);
        context.AddMetadata("authorization", "Bearer " + provider.token);
        kuksa_v2::ListMetadataRequest all;
        all.set_root("Vehicle");
        CHECK(provider.stub->ListMetadata(&context, all, &catalogue).ok());
    }
    CHECK(argc > 3 ? catalogue.metadata_size() > 0 : size_t(catalogue.metadata_size()) == types.size());

    std::vector<Case> cases;
    std::vector<ivx::vehicle::Row> rows;
    std::set<int> met;
    std::vector<std::string> leaves;
    std::vector<size_t> set;
    constexpr float Any = std::numeric_limits<float>::max();
    for (const auto& is : catalogue.metadata()) {
        const auto one = of(is);
        if (!one) std::fprintf(stderr, "%s is a %s\n", is.path().c_str(), kuksa_v2::DataType_Name(is.data_type()).c_str());
        CHECK(one);
        met.insert(is.data_type());
        const bool settable = is.entry_type() == kuksa_v2::ENTRY_TYPE_ACTUATOR && one->kind != Kind::List && is.path().rfind(Root, 0) == 0;
        if (settable) set.push_back(rows.size()), leaves.push_back(is.path().substr(Root.size()));
        rows.push_back({is.path(), one->kind, -Any, Any, settable});
        if (one->kind == Kind::Word) rows.back().words = {word(is)};
        rows.back().fixed = is.entry_type() == kuksa_v2::ENTRY_TYPE_ATTRIBUTE;
        cases.push_back(*one);
    }

    ivx::vehicle::Broker broker({databroker->address(), "", "", "", databroker->data + "/actuate.token", [] { return ivx::vehicle::Car::Parked; }}, rows,
                                [](const std::string& words) { std::printf("  %s\n", words.c_str()); });
    const auto publish = [&](size_t i) { return provider.put(std::string(rows[i].path), [&](auto& point) { *point.mutable_value() = cases[i].value; }); };
    std::vector<bool> read(rows.size());
    size_t left = rows.size();
    for (const auto until = std::chrono::steady_clock::now() + 40s; left && std::chrono::steady_clock::now() < until;) {
        for (size_t i = 0; i < rows.size(); ++i) if (!read[i]) CHECK(publish(i));
        std::this_thread::sleep_for(200ms);
        const auto now = broker.now();
        for (size_t i = 0; i < rows.size(); ++i)
            if (!read[i] && now[i] && now[i]->exact == cases[i].number && now[i] == float(cases[i].number) && now[i]->list == cases[i].list) read[i] = true, --left;
    }
    for (size_t i = 0; i < rows.size(); ++i)
        if (!read[i]) std::fprintf(stderr, "not read: %s, a %s\n", catalogue.metadata(int(i)).path().c_str(), kuksa_v2::DataType_Name(catalogue.metadata(int(i)).data_type()).c_str());
    CHECK(left == 0);
    std::printf("PASS VO-11 %zu signals of %zu types are read as they were published\n", rows.size(), met.size());

    {
        std::mutex mutex;
        std::map<std::string, std::string> carried;
        test::Carrier vehicle(provider, leaves, [&](const std::string& leaf, const kuksa_v2::Value& value) {
            std::lock_guard lock(mutex);
            carried[leaf] = value.SerializeAsString();
        });
        CHECK(vehicle.ready && !set.empty());
        for (size_t i = 0; i < set.size(); ++i) {
            const auto sent = broker.set(set[i], float(cases[set[i]].number));
            if (sent != ivx::vehicle::Broker::Sent::Taken) std::fprintf(stderr, "not set: %s\n", leaves[i].c_str());
            CHECK(sent == ivx::vehicle::Broker::Sent::Taken);
        }
        const auto said = [](const Case& is) {  // set() takes a float
            auto v = is.value;
            if (v.has_double_()) v.set_double_(float(is.number));
            if (v.has_int64()) v.set_int64(int64_t(float(is.number)));
            if (v.has_uint64()) v.set_uint64(uint64_t(float(is.number)));
            return v;
        };
        const auto all = [&] {
            std::lock_guard lock(mutex);
            for (size_t i = 0; i < set.size(); ++i)
                if (carried[leaves[i]] != said(cases[set[i]]).SerializeAsString()) return false;
            return true;
        };
        for (int i = 0; i < 100 && !all(); ++i) std::this_thread::sleep_for(20ms);
        CHECK(all());
        std::printf("PASS VO-12 %zu settings reach the vehicle in the type that its catalogue has, below zero too\n", set.size());
    }
    if (argc <= 3) ::unlink(databroker->vss.c_str());
    return 0;
}
