// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_fixed_array.hpp"
#include "opensim/script/lsl_runtime.hpp"
#include <array>
#include <chrono>
#include <condition_variable>
#include <future>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

using namespace opensim::script;
using namespace std::chrono_literals;

namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

template <class Checkpoint> const void *owner_identity(const Checkpoint &checkpoint) {
    if constexpr (requires { checkpoint.script_instance_owner; })
        return checkpoint.script_instance_owner.get();
    return nullptr;
}

struct CallbackGate {
    std::mutex mutex;
    std::condition_variable condition;
    std::array<bool, 2> entered{};
    bool released = false;
    bool callback_timed_out = false;

    void enter(std::size_t index) {
        std::unique_lock lock(mutex);
        entered[index] = true;
        condition.notify_all();
        if (!condition.wait_for(lock, 8s, [&] { return released; }))
            callback_timed_out = true;
    }

    void release() {
        std::lock_guard lock(mutex);
        released = true;
        condition.notify_all();
    }
};

LslCheckpoint snapshot(const LslInstance &instance) {
    auto checkpoint = instance.checkpoint();
    check(checkpoint.has_value(), "VM checkpoint unexpectedly unavailable");
    return *checkpoint;
}

void finish(LslInstance &instance) {
    for (unsigned attempt = 0; attempt != 128; ++attempt) {
        auto result = instance.run(64);
        check(result.status != LslRunStatus::Faulted, "VM faulted during concurrency control");
        if (result.status == LslRunStatus::Idle)
            return;
    }
    throw std::runtime_error("VM failed to reach idle");
}

void round(const std::shared_ptr<const LslProgram> &program, bool require_owner) {
    CallbackGate gate;
    std::array<LslHost, 2> hosts;
    for (std::size_t i = 0; i != hosts.size(); ++i) {
        hosts[i].clock_ticks = hosts[i].monotonic_ticks = [] { return 10000000; };
        hosts[i].chat = [&, i](const LslChat &) { gate.enter(i); };
    }
    LslInstance first(program, {}, hosts[0]);
    LslInstance second(program, {}, hosts[1]);
    auto first_run = std::async(std::launch::async, [&] { finish(first); });
    auto second_run = std::async(std::launch::async, [&] { finish(second); });
    bool both_callbacks_entered;
    {
        std::unique_lock lock(gate.mutex);
        both_callbacks_entered = gate.condition.wait_for(lock, 3s, [&] { return gate.entered[0] && gate.entered[1]; });
    }
    if (!both_callbacks_entered) {
        gate.release();
        first_run.get();
        second_run.get();
        throw std::runtime_error("Independent VMs serialized across blocked host callbacks");
    }

    // A collector must not wait for either busy owner to release its callback.
    // Both VMs hold live cyclic class graphs while collection runs.
    auto collection = std::async(std::launch::async, [] { collect_lsl_fixed_arrays(); });
    const bool collection_completed_while_busy = collection.wait_for(3s) == std::future_status::ready;
    gate.release();
    first_run.get();
    second_run.get();
    collection.get();
    check(collection_completed_while_busy, "Collector waited on a busy VM owner");
    check(!gate.callback_timed_out, "Host callback timed out before explicit release");

    const auto original = snapshot(first);
    const auto receiver_before = snapshot(second);
    const auto first_owner = owner_identity(original);
    const auto second_owner = owner_identity(receiver_before);
    if (require_owner)
        check(first_owner && second_owner && first_owner != second_owner,
              "Distinct real VMs must expose distinct stable checkpoint owners");
    check(original.globals.size() == 2 && std::get<std::int32_t>(original.globals[1]) == 9,
          "Collector damaged a busy VM's live class graph");

    const auto bytes_before = encode_lsl_checkpoint(original);
    auto invalid = original;
    invalid.globals[1] = std::string("incompatible integer global");
    check(!first.restore_checkpoint(invalid), "Incompatible restore unexpectedly admitted");
    const auto after_failure = snapshot(first);
    check(encode_lsl_checkpoint(after_failure) == bytes_before && owner_identity(after_failure) == first_owner,
          "Rejected restore changed VM state or stable owner identity");

    check(second.restore_checkpoint(original), "Valid cross-instance restore failed");
    const auto receiver_after = snapshot(second);
    check(owner_identity(receiver_after) == second_owner, "Restore replaced the receiving VM's stable owner");
    check(std::get<std::int32_t>(receiver_after.globals[1]) == 9, "Valid restore lost global state");
    first.reset();
    check(owner_identity(snapshot(first)) == first_owner, "Reset replaced the stable VM owner");
    check(first.restore_checkpoint(original), "Valid same-instance restore failed after reset");
    check(owner_identity(snapshot(first)) == first_owner, "Restore after reset replaced the stable VM owner");
}
} // namespace

int main(int argc, char **argv) {
    try {
        const bool require_owner = argc == 2 && std::string_view(argv[1]) == "--require-owner";
        const auto compiled = compile_lsl(R"lsl(
YOption allowall;

class Node {
    public object back;
    public integer n = 9;
}

Node a;
integer value;

default {
    state_entry() {
        a = new Node();
        a.back = a;
        llSay(0, "gate");
        value = a.n;
    }
}
)lsl");
        if (!compiled)
            for (const auto &diagnostic : compiled.diagnostics)
                std::cerr << diagnostic.line << ':' << diagnostic.column << ' ' << diagnostic.message << '\n';
        check(bool(compiled), "Concurrency control source did not compile");
        for (unsigned i = 0; i != 8; ++i)
            round(compiled.program, require_owner);
        collect_lsl_fixed_arrays();
        std::cout << "PASS: 8 independent-VM callback/collector rounds and atomic restore/reset controls; "
                  << (require_owner ? "real stable-owner identity required" : "baseline owner API optional") << '\n';
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
