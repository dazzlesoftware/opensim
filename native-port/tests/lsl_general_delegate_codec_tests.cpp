// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_fixed_array.hpp"
#ifndef OPENSIM_CHECKPOINT_BASELINE_ONLY
#include "opensim/script/lsl_script_delegate.hpp"
#endif
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace opensim::script;

namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

LslCheckpoint base() {
    LslCheckpoint checkpoint;
    checkpoint.program_hash = std::string(32, 'a');
    checkpoint.state = "default";
    checkpoint.globals = {std::int32_t{7}};
    checkpoint.initialized_globals = checkpoint.globals.size();
    return checkpoint;
}

std::vector<std::pair<std::string, LslCheckpoint>> legacy_cases() {
    std::vector<std::pair<std::string, LslCheckpoint>> cases;
    cases.emplace_back("scalar", base());
    auto nulls = base();
    nulls.globals = {LslNullObject{}, LslNullString{}, LslNullList{}};
    cases.emplace_back("nullable", nulls);
    auto lists = base();
    auto list = std::make_shared<const LslList>(LslList{{std::int32_t{3}, std::string{"text"}}});
    lists.globals = {list, list};
    cases.emplace_back("shared-list", lists);
    auto objects = base();
    objects.globals = {make_lsl_object_box(std::int32_t{4})};
    cases.emplace_back("object-box", objects);
    auto arrays = base();
    arrays.globals = {make_lsl_fixed_array(LslFixedArrayKind::Integer, 2)};
    cases.emplace_back("fixed-array", arrays);
    for (auto &[name, checkpoint] : cases)
        checkpoint.initialized_globals = checkpoint.globals.size();
    return cases;
}

std::vector<std::uint8_t> read(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    check(input.good(), "Pinned baseline golden is absent");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void legacy(const std::filesystem::path &root) {
    for (const auto &[name, checkpoint] : legacy_cases())
        for (const bool persistent : {false, true}) {
            const auto bytes =
                persistent ? encode_persistent_lsl_checkpoint(checkpoint) : encode_lsl_checkpoint(checkpoint);
            const auto path = root / (name + (persistent ? "-persistent.bin" : "-internal.bin"));
#ifdef OPENSIM_CHECKPOINT_BASELINE_ONLY
            std::filesystem::create_directories(root);
            std::ofstream output(path, std::ios::binary);
            output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            check(output.good(), "Baseline golden write failed");
#else
            const auto original = read(path);
            check(bytes == original, "No-delegate checkpoint bytes or schema changed from pinned baseline");
            check(bytes.size() >= 4 && bytes[3] < 28 && decode_lsl_checkpoint(bytes).has_value(),
                  "Legacy schema or readability changed");
#endif
        }
}

#ifndef OPENSIM_CHECKPOINT_BASELINE_ONLY
// Codec authority controls only. This fake target is not an execution owner or
// proof of actual VM/Host lifetime; root owns those independent runtime tests.
struct Target final : LslScriptInstanceTarget {
    std::string_view script_source_hash() const noexcept override {
        return "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    }

    std::unique_ptr<LslScriptInstanceGraphLease> try_acquire_graph_lease() const override {
        return std::make_unique<LslScriptInstanceGraphLease>();
    }

    void trace_script_values(const ValueVisitor &) const override {}

    void clear_script_values() const noexcept override {}
};

void delegates() {
    auto typed_null = base();
    typed_null.globals = {LslNullObject{}};
    typed_null.script_delegate_source_enabled = true;
    const auto wire = encode_lsl_checkpoint(typed_null);
    const auto persistent_wire = encode_persistent_lsl_checkpoint(typed_null);
    check(wire.at(3) == 28 && persistent_wire.at(3) == 28,
          "Declared all-null delegate program did not select schema28");
    const auto restored_null = decode_lsl_checkpoint(wire);
    check(restored_null && restored_null->script_delegate_source_enabled &&
              !restored_null->script_delegate_resume_pending &&
              std::holds_alternative<LslNullObject>(restored_null->globals.at(0)),
          "All-null declaration marker lost on receive");
    auto pending = typed_null;
    pending.script_delegate_resume_pending = true;
    const auto pending_copy = decode_lsl_checkpoint(encode_lsl_checkpoint(pending));
    check(pending_copy && pending_copy->script_delegate_resume_pending, "Real-source pending flag lost");
    for (const auto tail : {std::pair{0u, 1u}, std::pair{0u, 0u}, std::pair{2u, 0u}, std::pair{1u, 2u}}) {
        auto malformed = wire;
        check(malformed.size() > 2 && malformed[malformed.size() - 2] == 1 && malformed.back() == 0,
              "Schema28 flag-tail fixture assumptions changed");
        malformed[malformed.size() - 2] = static_cast<std::uint8_t>(tail.first);
        malformed.back() = static_cast<std::uint8_t>(tail.second);
        check(!decode_lsl_checkpoint(malformed), "Malformed/noncanonical source and pending flags admitted");
    }
    auto owner = std::make_shared<Target>();
    auto foreign = std::make_shared<Target>();
    const auto delegate = make_lsl_script_delegate("Work(integer)", "Callback", "integer(integer)", "trusted::Work",
                                                   typed_null.program_hash, owner);
    auto nested = base();
    nested.script_delegate_source_enabled = true;
    nested.script_instance_owner = owner;
    auto list = std::make_shared<const LslList>(LslList{{delegate, delegate}});
    nested.globals = {list};
    for (const bool persistent : {false, true}) {
        const auto encoded = persistent ? encode_persistent_lsl_checkpoint(nested) : encode_lsl_checkpoint(nested);
        const auto received = decode_lsl_checkpoint(encoded);
        check(encoded.at(3) == 28 && received, "Nested delegate graph did not select schema28");
        const auto restored_list = std::get<std::shared_ptr<const LslList>>(received->globals.at(0));
        const auto first = std::get<std::shared_ptr<const LslScriptDelegate>>(restored_list->items.at(0));
        const auto second = std::get<std::shared_ptr<const LslScriptDelegate>>(restored_list->items.at(1));
        check(first && first == second && first->receiving_instance && !first->target && first->native_function.empty(),
              "Delegate alias split or foreign execution authority escaped into decoded marker");
    }
    nested.script_instance_owner = foreign;
    bool rejected = false;
    try {
        (void)encode_persistent_lsl_checkpoint(nested);
    } catch (const std::runtime_error &error) {
        rejected = std::string(error.what()) ==
                   "NotSupportedException: BinaryFormatter serialization and deserialization are disabled within this "
                   "application. See https://aka.ms/binaryformatter for more information.";
    }
    check(rejected, "Foreign owner was silently converted into receiving-instance authority");
    check(delegate->target == owner && !delegate->receiving_instance && delegate->native_function == "trusted::Work",
          "Failed foreign persistence mutated live delegate authority");
}
#endif
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected pinned baseline golden directory");
        legacy(argv[1]);
#ifndef OPENSIM_CHECKPOINT_BASELINE_ONLY
        delegates();
        std::cout << "PASS10 exact legacy byte comparisons and delegate schema/flags/alias/owner codec controls\n";
#else
        std::cout << "Wrote10 baseline checkpoint goldens; provenance must be recorded separately\n";
#endif
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
