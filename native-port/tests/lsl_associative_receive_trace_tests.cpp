// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_fixed_array.hpp"
#include <iostream>
#include <stdexcept>
using namespace opensim::script;

namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

void provenance_and_aliases() {
    const auto array = std::get<std::shared_ptr<const LslAssociativeArray>>(make_lsl_associative_array());
    lsl_associative_set(array, std::int32_t{7}, std::int32_t{8});
    LslCheckpoint source;
    source.program_hash = std::string(32, 'a');
    source.state = "default";
    source.globals = {array, array};
    const auto wire = encode_persistent_lsl_checkpoint(source);
    const auto decoded = decode_lsl_checkpoint(wire);
    check(decoded.has_value(), "Persistent associative wire rejected");
    const auto trace = decoded->associative_receive_trace;
    check(trace && trace->definitions.size() == 1, "Alias produced repeated receive definitions");
    const auto target = std::get<std::shared_ptr<const LslAssociativeArray>>(decoded->globals[0]);
    check(std::get<std::shared_ptr<const LslAssociativeArray>>(decoded->globals[1]) == target,
          "Persistent array alias split");
    const auto &definition = trace->definitions[0];
    check(definition.array.lock() == target && definition.entries.size() == 1,
          "Receive definition does not bind the decoded graph");
    check(std::get<std::int32_t>(unbox_lsl_value(definition.entries[0].first)) == 7 &&
              std::get<std::int32_t>(unbox_lsl_value(definition.entries[0].second)) == 8,
          "Wire key/value receive order was lost");
    check(encode_persistent_lsl_checkpoint(*decoded) == wire, "Transient provenance altered external wire bytes");
    const auto internal = decode_lsl_checkpoint(encode_lsl_checkpoint(source));
    check(internal && !internal->associative_receive_trace, "Internal decode was mislabeled as a receive");
}

void trace_lifetime() {
    const auto array = std::get<std::shared_ptr<const LslAssociativeArray>>(make_lsl_associative_array());
    lsl_associative_set(array, std::string("self"), array);
    LslCheckpoint source;
    source.program_hash = std::string(32, 'b');
    source.state = "default";
    source.globals = {array};
    const auto wire = encode_persistent_lsl_checkpoint(source);
    std::weak_ptr<const LslAssociativeArray> observed;
    {
        const auto decoded = decode_lsl_checkpoint(wire);
        check(decoded && decoded->associative_receive_trace, "Self-cycle receive trace missing");
        observed = std::get<std::shared_ptr<const LslAssociativeArray>>(decoded->globals[0]);
        collect_lsl_fixed_arrays();
        check(!observed.expired(), "Rooted received cycle cleared");
    }
    collect_lsl_fixed_arrays();
    check(observed.expired(), "Receive provenance introduced an ownership cycle");
    lsl_associative_clear(array);
}
} // namespace

int main() {
    try {
        provenance_and_aliases();
        trace_lifetime();
        std::cout << "Associative receive provenance controls passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
