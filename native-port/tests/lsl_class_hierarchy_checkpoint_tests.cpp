// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include <iostream>
#include <stdexcept>

using namespace opensim::script;

namespace {
using Class = std::shared_ptr<const LslScriptClass>;

void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}

std::shared_ptr<LslScriptClassDescriptor> descriptor(std::string name, std::int32_t index) {
    auto result = std::make_shared<LslScriptClassDescriptor>();
    result->source_hash = "hierarchy-source";
    result->canonical_name = std::move(name);
    result->class_index = index;
    result->instance_sizes[3] = 2; // Actual original shared Base/Derived layout.
    return result;
}

void round_trip() {
    auto base = descriptor("Base", 1);
    base->virtual_slots.push_back({"Base", "Base.Read()", "native_Base_Read:10:Base", "integer()"});
    auto derived = descriptor("Derived", 2);
    derived->base_types.push_back({"Base", 1});
    derived->virtual_slots.push_back({"Derived", "Derived.Read()", "native_Derived_Read:10:Derived", "integer()"});
    check(valid_lsl_script_class_hierarchy(*base) && valid_lsl_script_class_hierarchy(*derived),
          "Valid hierarchy rejected");
    check(lsl_script_class_is_a(*derived, *base) && !lsl_script_class_is_a(*base, *derived), "Subtype direction wrong");
    auto unrelated = descriptor("OtherCallerName", 1);
    unrelated->source_hash = "foreign-caller";
    check(lsl_script_class_is_a(*derived, *unrelated), "Original object-owner numeric target semantics lost");
    auto semantic = *derived;
    semantic.virtual_slots[0].native_function = "another-loaded-helper";
    check(same_lsl_script_class_type(*derived, semantic), "Portable type equality depends on native helper spelling");
    auto value = std::get<Class>(make_lsl_script_class(derived));
    value->instance_arrays[3] = {std::int32_t{4}, std::int32_t{5}};
    auto plain = descriptor("Plain", 3);
    auto old = std::get<Class>(make_lsl_script_class(plain));
    LslCheckpoint cp;
    cp.program_hash = "hierarchy-checkpoint";
    cp.state = "default";
    cp.globals = {value, value, make_lsl_associative_array(), old};
    cp.initialized_globals = cp.globals.size();
    auto wire = encode_lsl_checkpoint(cp);
    check(wire[3] == 26, "Hierarchy did not select schema26");
    auto decoded = decode_lsl_checkpoint(wire);
    check(bool(decoded), "Mixed hierarchy/empty associative/plain class packet rejected");
    auto restored = std::get<Class>(decoded->globals[0]);
    check(restored == std::get<Class>(decoded->globals[1]), "Hierarchy object alias split");
    check(restored->descriptor->canonical_name == "Derived" && restored->descriptor->base_types == derived->base_types,
          "Upcast/checkpoint retagged actual Derived object");
    check(restored->descriptor->virtual_slots[0].native_function == derived->virtual_slots[0].native_function,
          "Internal loaded-program helper identity lost");
    check(encode_lsl_checkpoint(*decoded) == wire, "Internal hierarchy encoding unstable");
    const auto external_wire = encode_persistent_lsl_checkpoint(cp);
    check(external_wire[3] == 26, "Persistent hierarchy lost semantic envelope");
    auto external = decode_lsl_checkpoint(external_wire);
    check(bool(external), "Persistent hierarchy rejected");
    auto portable = std::get<Class>(external->globals[0]);
    check(portable->descriptor->virtual_slots[0].native_function.empty() &&
              same_lsl_script_class_type(*portable->descriptor, *derived),
          "Persistent helper authority not stripped/semantic binding changed");
    auto legacy = wire;
    legacy[3] = 25;
    check(!decode_lsl_checkpoint(legacy), "Older envelope admitted hierarchy payload");
    for (std::size_t n = 0; n < wire.size(); ++n)
        check(!decode_lsl_checkpoint(std::span(wire).first(n)), "Truncated hierarchy packet accepted");
    LslCheckpoint old_cp;
    old_cp.program_hash = cp.program_hash;
    old_cp.state = cp.state;
    old_cp.globals = {old};
    old_cp.initialized_globals = 1;
    check(encode_lsl_checkpoint(old_cp)[3] == 22, "Plain indexed class changed old schema selection");
    const auto pristine = *derived;
    const auto rejects = [&] {
        try {
            (void)encode_lsl_checkpoint(cp);
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    derived->base_types.push_back({"Base", 8});
    check(rejects(), "Duplicate ancestor name accepted");
    *derived = pristine;
    derived->base_types[0].class_index = derived->class_index;
    check(rejects(), "Self ancestor index accepted");
    *derived = pristine;
    derived->virtual_slots[0].declaring_type = "Unrelated";
    check(rejects(), "Unknown virtual binding owner accepted");
    *derived = pristine;
    derived->virtual_slots[0].source_method = "Base.Read()";
    check(rejects(), "Mismatched qualified virtual method accepted");
    *derived = pristine;
    derived->virtual_slots[0].delegate_signature = "invalid";
    check(rejects(), "Invalid delegate signature accepted");
    *derived = pristine;
    check(encode_lsl_checkpoint(cp) == wire, "Rejected metadata checks mutated graph");
}
} // namespace

int main() {
    try {
        round_trip();
        collect_lsl_fixed_arrays();
        std::cout << "Hierarchy metadata/schema26 controls passed; runtime dispatch remains separate\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
