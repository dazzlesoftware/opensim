// Synthetic native graph safety; no CLR source admission claim.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_fixed_array.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Box = std::shared_ptr<const LslObjectBox>;
using List = std::shared_ptr<const LslList>;

Box create() {
    return std::get<Box>(make_lsl_object_box(std::int32_t{1}));
}

void bare_self_and_clone() {
    auto box = create();
    std::weak_ptr<const LslObjectBox> observed = box;
    box->value = box; // Public mutable native storage; deliberately not valid CLR box payload.
    check(!valid_lsl_object_box(*box), "Syntheticref box mustnotbeaccepted asvalid CLR payload");
    collect_lsl_fixed_arrays();
    check(std::get<Box>(box->value) == box, "RootedbareBox selfcycle collected");
    auto clone = std::get<Box>(clone_lsl_associative_graph(box));
    std::weak_ptr<const LslObjectBox> cloned = clone;
    check(clone != box && std::get<Box>(clone->value) == clone, "BareBox clone splitcycle or retainedsource");
    LslCheckpoint invalid;
    invalid.program_hash = "bare-box-invalid";
    invalid.globals = {box};
    bool rejected = false;
    try {
        (void)encode_lsl_checkpoint(invalid);
    } catch (const std::exception &) {
        rejected = true;
    }
    check(rejected, "Referenceboxedpayload enteredcheckpoint wire");
    invalid.globals.clear();
    box.reset();
    collect_lsl_fixed_arrays();
    check(observed.expired() && !cloned.expired(), "BareBox sourcecycle leak or rootedclone collected");
    clone.reset();
    collect_lsl_fixed_arrays();
    check(cloned.expired(), "BareBox clonedcycle leaked");
}

void bare_box_list() {
    auto box = create();
    auto list = std::make_shared<LslList>();
    list->items = {box};
    box->value = List(list);
    std::weak_ptr<const LslObjectBox> observed = box;
    std::weak_ptr<const LslList> items = list;
    collect_lsl_fixed_arrays();
    check(std::get<List>(box->value) == List(list) && list->items.size() == 1, "RootedBoxList graph collected");
    box.reset();
    collect_lsl_fixed_arrays();
    check(!observed.expired() && !items.expired(), "ExternalList root failedtopreserve bareBox");
    list.reset();
    collect_lsl_fixed_arrays();
    check(observed.expired() && items.expired(), "BareBoxList graph leaked withouttrackedcontainer owner");
}

void decoded_box() {
    LslCheckpoint source;
    source.program_hash = "bare-box-valid";
    source.globals = {create()};
    const auto wire = encode_lsl_checkpoint(source);
    auto decoded = decode_lsl_checkpoint(wire);
    check(decoded && decoded->globals.size() == 1, "ValidprimitiveBox checkpoint rejected");
    auto box = std::get<Box>(decoded->globals[0]);
    check(valid_lsl_object_box(*box), "DecodedprimitiveBox invalid");
    std::weak_ptr<const LslObjectBox> observed = box;
    box->value = box;
    decoded.reset();
    collect_lsl_fixed_arrays();
    check(!observed.expired() && std::get<Box>(box->value) == box, "RooteddecodedBox collected");
    box.reset();
    collect_lsl_fixed_arrays();
    check(observed.expired(), "DecodedbareBox creation wasnotregistered");
}
} // namespace

int main() {
    try {
        bare_self_and_clone();
        bare_box_list();
        decoded_box();
        std::cout << "BareBox creation/decoder/clone rooted andunrooted graph controls; syntheticonly.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
