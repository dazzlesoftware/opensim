// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_fixed_array.hpp"
#include "opensim/script/lsl_runtime.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include <iostream>
#include <stdexcept>

using namespace opensim::script;

namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

void finish(LslInstance &instance) {
    for (unsigned attempt = 0; attempt != 128; ++attempt) {
        const auto result = instance.run(64);
        check(result.status != LslRunStatus::Faulted, "Real delegate lifetime source faulted");
        if (result.status == LslRunStatus::Idle)
            return;
    }
    throw std::runtime_error("Real delegate lifetime source failed to become idle");
}
} // namespace

int main() {
    try {
        const auto compiled = compile_lsl(R"lsl(
YOption allowall;

delegate integer Callback(integer x);
Callback held;
integer calls;
integer result;

integer Work(integer x) {
    ++calls;
    return x + 2;
}

default {
    state_entry() {
        held = Work;
        result = held(3);
    }
}
)lsl");
        if (!compiled)
            for (const auto &diagnostic : compiled.diagnostics)
                std::cerr << diagnostic.line << ':' << diagnostic.column << ' ' << diagnostic.message << '\n';
        check(bool(compiled), "Real delegate lifetime source did not compile");

        for (unsigned round = 0; round != 8; ++round) {
            std::shared_ptr<const LslScriptDelegate> exported;
            std::weak_ptr<const LslScriptInstanceTarget> owner;
            {
                LslHost host;
                host.clock_ticks = host.monotonic_ticks = [] { return 10000000; };
                LslInstance instance(compiled.program, {}, host);
                finish(instance);
                const auto checkpoint = instance.checkpoint();
                check(checkpoint.has_value(), "Real VM checkpoint unavailable");
                check(bool(checkpoint->script_instance_owner), "Real VM owner missing");
                owner = checkpoint->script_instance_owner;
                for (const auto &value : checkpoint->globals)
                    if (const auto *delegate = std::get_if<std::shared_ptr<const LslScriptDelegate>>(&value)) {
                        check(!exported, "Unexpected second delegate global");
                        exported = *delegate;
                    }
                check(bool(exported), "Expected exported global delegate missing");
                check(exported->target == checkpoint->script_instance_owner,
                      "Delegate receiver is not the actual checkpoint VM owner");
                check(valid_lsl_script_delegate(*exported), "Exported delegate storage invalid");
            }

            // Only the exported delegate remains as an external root. The
            // facade, checkpoint, and host functors above have been released.
            // No callback invocation after host service destruction is claimed.
            collect_lsl_fixed_arrays();
            check(!owner.expired(), "Exported delegate did not retain the actual VM");
            check(exported->target && valid_lsl_script_delegate(*exported),
                  "Collection cleared an externally rooted delegate receiver");

            exported.reset();
            for (unsigned attempt = 0; attempt != 4 && !owner.expired(); ++attempt)
                collect_lsl_fixed_arrays();
            check(owner.expired(), "Unrooted real VM/delegate cycle was not reclaimed");
        }
        std::cout << "PASS: 8 actual VM exported-delegate retention and cycle reclamation rounds\n";
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
