// Bounded representation/ownership controls, not source VM execution proofs.
#include "opensim/script/lsl_script_delegate.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include <iostream>
#include <mutex>
#include <stdexcept>
using namespace opensim::script;

namespace {
void check(bool result, const char *message) {
    if (!result)
        throw std::runtime_error(message);
}

struct Owner final : LslScriptInstanceTarget {
    static inline int alive = 0;
    mutable std::vector<LslValue> values;
    mutable std::recursive_mutex mutex;

    struct Lease final : LslScriptInstanceGraphLease {
        std::unique_lock<std::recursive_mutex> lock;

        explicit Lease(std::recursive_mutex &mutex) : lock(mutex, std::try_to_lock) {}
    };

    std::unique_ptr<LslScriptInstanceGraphLease> try_acquire_graph_lease() const override {
        auto lease = std::make_unique<Lease>(mutex);
        if (!lease->lock.owns_lock())
            return {};
        return lease;
    }

    Owner() {
        ++alive;
    }

    ~Owner() override {
        --alive;
    }

    std::string_view script_source_hash() const noexcept override {
        return "source-hash";
    }

    void trace_script_values(const ValueVisitor &visit) const override {
        for (const auto &value : values)
            visit(value);
    }

    void clear_script_values() const noexcept override {
        values.clear();
    }
};
} // namespace

int main() {
    try {
        std::weak_ptr<const LslScriptInstanceTarget> old_owner;
        std::weak_ptr<const LslScriptDelegate> old_delegate;
        std::shared_ptr<const LslScriptDelegate> exported;
        {
            auto owner = std::make_shared<Owner>();
            register_lsl_script_instance_target(owner);
            auto delegate = make_lsl_script_delegate("Work(integer)", "Callback", "integer(integer)", "Work:integer",
                                                     "source-hash", owner);
            old_owner = owner;
            old_delegate = delegate;
            {
                std::lock_guard lock(lsl_reference_graph_mutex());
                owner->values.push_back(delegate); // Actual strong owner cycle.
            }
            exported = delegate;
        }
        collect_lsl_fixed_arrays();
        check(Owner::alive == 1 && !old_owner.expired() && !old_delegate.expired(),
              "An exported delegate must keep its script instance alive");
        check(exported->target == old_owner.lock() && lsl_script_delegate_object_size(exported) == 8,
              "Delegate target identity and leaf size must be preserved");
        exported.reset();
        collect_lsl_fixed_arrays();
        check(Owner::alive == 0 && old_owner.expired() && old_delegate.expired(),
              "Unrooted VM-global-delegate self cycle must collect");
        {
            auto owner = std::make_shared<Owner>();
            auto a = make_lsl_script_delegate("Work(integer)", "Callback", "integer(integer)", "Work:integer",
                                              "source-hash", owner);
            auto b = a;
            check(a == b && same_lsl_script_delegate(*a, *b), "Observed same-value alias must stay identical");
            auto pending =
                make_lsl_receiving_script_delegate("Work(integer)", "Callback", "integer(integer)", "source-hash");
            check(valid_lsl_script_delegate(*pending) && pending->receiving_instance && !pending->target,
                  "Portable receiving-instance marker must remain inert");
            bool rejected = false;
            try {
                (void)same_lsl_script_delegate(*a, *pending);
            } catch (const std::invalid_argument &) {
                rejected = true;
            }
            check(rejected, "Unbound receiving-instance data must not perform runtime equality");
        }
        collect_lsl_fixed_arrays();
        check(Owner::alive == 0, "All temporary target ownership must release");
        std::cout << "PASS strong script-instance target lifetime and self-cycle collection controls\n";
    } catch (const std::exception &failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
