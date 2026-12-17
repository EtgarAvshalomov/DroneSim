#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

#include "check.h"
#include "dronesim/sender_options.hpp"

using namespace dronesim;

static SenderOptions parse(std::initializer_list<const char*> args) {
    std::vector<const char*> argv{"drone_sim"};
    argv.insert(argv.end(), args);
    return parse_sender_options(static_cast<int>(argv.size()), argv.data());
}

static bool rejects(std::initializer_list<const char*> args) {
    try {
        parse(args);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

static void test_defaults() {
    const SenderOptions o = parse({});
    CHECK(o.port == kDefaultPort);
    CHECK(o.count == 0);
    CHECK(!o.seed.has_value());
    CHECK(o.faults.drop_pct == 0 && o.faults.duplicate_pct == 0);
    CHECK(o.faults.reorder_pct == 0 && o.faults.corrupt_pct == 0);
}

static void test_every_option() {
    const SenderOptions o = parse({"--port", "6000", "--drop", "2", "--dup", "1", "--reorder", "3",
                                   "--corrupt", "4", "--count", "10000", "--seed", "42"});
    CHECK(o.port == 6000);
    CHECK(o.faults.drop_pct == 2);
    CHECK(o.faults.duplicate_pct == 1);
    CHECK(o.faults.reorder_pct == 3);
    CHECK(o.faults.corrupt_pct == 4);
    CHECK(o.count == 10000);
    CHECK(o.seed == 42u);
}

static void test_any_order_and_last_one_wins() {
    const SenderOptions o = parse({"--seed", "1", "--drop", "5", "--drop", "7"});
    CHECK(o.faults.drop_pct == 7);
    CHECK(o.seed == 1u);
}

static void test_limits() {
    CHECK(parse({"--port", "1"}).port == 1);
    CHECK(parse({"--port", "65535"}).port == 65535);
    CHECK(parse({"--drop", "100"}).faults.drop_pct == 100);
    CHECK(parse({"--seed", "0"}).seed == 0u);
    CHECK(parse({"--seed", "4294967295"}).seed == 4294967295u);
}

static void test_rejects_bad_input() {
    CHECK(rejects({"--speed", "3"}));     // unknown option
    CHECK(rejects({"drop", "3"}));        // no dashes
    CHECK(rejects({"--drop"}));           // missing value
    CHECK(rejects({"--drop", ""}));
    CHECK(rejects({"--drop", "abc"}));
    CHECK(rejects({"--drop", "5x"}));     // trailing garbage
    CHECK(rejects({"--drop", "-1"}));
    CHECK(rejects({"--drop", "2.5"}));
    CHECK(rejects({"--drop", "101"}));
    CHECK(rejects({"--port", "0"}));
    CHECK(rejects({"--port", "65536"}));
    CHECK(rejects({"--seed", "4294967296"}));  // does not fit in 32 bits
}

static void test_rejects_percentages_above_100_together() {
    CHECK(rejects({"--drop", "50", "--dup", "30", "--reorder", "20", "--corrupt", "1"}));
    CHECK(!rejects({"--drop", "50", "--dup", "30", "--reorder", "20"}));
}

static void test_error_message_names_the_option() {
    try {
        parse({"--corrupt", "abc"});
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("--corrupt") != std::string::npos);
    }
}

int main() {
    RUN(test_defaults);
    RUN(test_every_option);
    RUN(test_any_order_and_last_one_wins);
    RUN(test_limits);
    RUN(test_rejects_bad_input);
    RUN(test_rejects_percentages_above_100_together);
    RUN(test_error_message_names_the_option);
    return finish();
}
