#include "opensim/framework/text.hpp"
#include "opensim/script/yengine_object_code.hpp"
// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Isolated, unbuilt source/API acceptance. No runtime pass is claimed.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include <iostream>
#include <memory>

using namespace utf16_test;

namespace {
using Delegate = std::shared_ptr<const LslScriptDelegate>;
constexpr std::string_view list_fault = "Exception: Unknown type in List.Size: integer(integer)";

std::string declaration(const std::string &alias) {
    return "YOption allowall;\ndelegate integer " + alias + "(integer x);";
}

LslCompileResult required_compile(const std::string &source, const std::string &where) {
    auto result = compile_lsl(source);
    std::string messages;
    for (const auto &diagnostic : result.diagnostics)
        messages += " " + diagnostic.message;
    check(bool(result), where + ": REQUIRED source failed to compile:" + messages);
    return result;
}

LslCheckpoint run_idle(LslInstance &vm, const std::string &where) {
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        check(result.error.empty(), where + ": source faulted: " + result.error);
        if (result.status == LslRunStatus::Idle) {
            const auto cp = vm.checkpoint();
            check(cp.has_value(), where + ": terminal checkpoint missing");
            return *cp;
        }
        check(result.status != LslRunStatus::Sleeping, where + ": unexpected suspension");
    }
    throw std::runtime_error(where + ": execution bound exceeded");
}

void check_text(const LslValue &value, const std::string &expected, const std::string &where) {
    const auto units = lsl_string_code_units(value);
    check(units && framework::utf8(*units) == expected, where + ": source alias differs from CLR signature");
}

void name_and_public_sizes(const std::string &alias) {
    // Separate programs avoid the original duplicate-CLR-type loader failure
    // when two differently named declarations share a signature in one source.
    const auto source = declaration(alias) + alias +
                        " held;string name;string boxedname;integer after;"
                        "integer Work(integer x){return x+2;}default{state_entry(){held=Work;"
                        "name=xmrTypeName(held);boxedname=xmrTypeName((object)held);after=1;}}";
    const auto compiled = required_compile(source, alias + "/type-name");
    LslHost host;
    host.heap_limit_bytes = 100000000;
    LslInstance vm(compiled.program, LslContext{}, host);
    const auto cp = run_idle(vm, alias + "/type-name");
    check(cp.globals.size() == 4, alias + ": source globals missing");
    check_text(cp.globals[1], alias, alias + "/direct");
    check_text(cp.globals[2], alias, alias + "/boxed");
    const auto after = std::get_if<std::int32_t>(&cp.globals[3]);
    check(after && *after == 1, alias + ": type-name entry did not finish");
    const auto pointer = std::get_if<Delegate>(&cp.globals[0]);
    check(pointer && *pointer && valid_lsl_script_delegate(**pointer) && !(*pointer)->receiving_instance &&
              (*pointer)->target == cp.script_instance_owner && (*pointer)->source_method == "Work(integer)" &&
              (*pointer)->delegate_signature == "integer(integer)",
          alias + ": actual exported VM delegate missing");
    check(lsl_script_class_object_size(cp.globals[0]) == 8, alias + ": delegate Object.Size must be 8");
    check(lsl_script_class_object_size(LslValue{Delegate{}}) == 0 &&
              lsl_script_class_object_size(LslValue{LslNullObject{}}) == 0,
          alias + ": typed/default null delegate Object.Size must be 0");

    auto mutable_list = std::make_shared<LslList>();
    mutable_list->items = {cp.globals[0]};
    const std::shared_ptr<const LslList> list = mutable_list;
    bool rejected = false;
    try {
        (void)lsl_script_class_object_size(LslValue{list});
    } catch (const std::exception &error) {
        rejected = true;
        check(error.what() == list_fault, alias + ": List.Size fault must use actual CLR signature, not alias");
    }
    check(rejected, alias + ": List.Size incorrectly accepted a delegate payload");
    check(mutable_list->items.size() == 1 && std::get<Delegate>(mutable_list->items[0]) == *pointer,
          alias + ": failing shared List.Size mutated payload identity");
}

void source_list_fault(const std::string &alias) {
    const auto source =
        declaration(alias) + alias +
        " held;list values=[7];integer before;integer after;"
        "integer Work(integer x){return x+2;}default{state_entry(){held=Work;before=1;values=[held];after=1;}}";
    const auto compiled = required_compile(source, alias + "/source-list");
    LslHost host;
    host.heap_limit_bytes = 100000000;
    LslInstance vm(compiled.program, LslContext{}, host);
    bool faulted = false;
    std::optional<std::int32_t> heap_before_assignment;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        if (result.status == LslRunStatus::Faulted) {
            check(result.error == list_fault, alias + ": source list allocation fault differs: " + result.error);
            faulted = true;
            break;
        }
        check(result.error.empty() && result.status != LslRunStatus::Idle && result.status != LslRunStatus::Sleeping,
              alias + ": source list allocation became success or unexpected suspension");
        if (const auto saved = vm.checkpoint(); saved && saved->globals.size() == 4) {
            const auto before = std::get_if<std::int32_t>(&saved->globals[2]);
            if (before && *before == 1)
                heap_before_assignment = vm.heap_bytes_used();
        }
    }
    check(faulted, alias + ": source list allocation did not exercise private heap rejection");
    check(!vm.checkpoint(), alias + ": fault must not become a restorable checkpoint");
    auto view = vm.inspect_state();
    check(view.fault == list_fault && view.globals.size() == 4, alias + ": retained diagnostic state missing");
    const auto before = std::get_if<std::int32_t>(&view.globals[2]);
    const auto after = std::get_if<std::int32_t>(&view.globals[3]);
    check(before && *before == 1 && after && *after == 0, alias + ": list fault ordering/effects differ");
    // The [7] sentinel guards destination preservation instead of accepting a
    // failure after the assignment already replaced its prior valid payload.
    const auto list = std::get_if<std::shared_ptr<const LslList>>(&view.globals[1]);
    check(list && *list && (*list)->items.size() == 1, alias + ": prior list destination was overwritten");
    const auto sentinel = unbox_lsl_value((*list)->items[0]);
    const auto integer = std::get_if<std::int32_t>(&sentinel);
    check(integer && *integer == 7, alias + ": prior list sentinel changed");
    check(heap_before_assignment && vm.heap_bytes_used() == *heap_before_assignment,
          alias + ": failed List.Size changed the prior heap ledger");
    check(view.total_heap_bytes == vm.heap_bytes_used(), alias + ": diagnostic heap differs from public usage");
    // Modifying a diagnostic List carrier must not modify retained live storage.
    // The accessor is non-restorable and detaches graphs, not just the vector.
    (*list)->items[0] = std::int32_t{9};
    const auto reread = vm.inspect_state();
    const auto retained = std::get<std::shared_ptr<const LslList>>(reread.globals[1]);
    const auto retained_cell = unbox_lsl_value(retained->items.at(0));
    const auto retained_integer = std::get_if<std::int32_t>(&retained_cell);
    check(retained_integer && *retained_integer == 7 && reread.total_heap_bytes == view.total_heap_bytes,
          alias + ": diagnostic graph copy mutated the faulted VM");
}
} // namespace

int main() {
    std::vector<std::string> failures;
    unsigned names = 0, allocation_faults = 0;
    for (const auto &alias : {std::string("Callback"), std::string("Other")}) {
        try {
            name_and_public_sizes(alias);
            ++names;
        } catch (const std::exception &error) {
            failures.push_back(alias + "/type-name/public-size: " + error.what());
        }
        try {
            source_list_fault(alias);
            ++allocation_faults;
        } catch (const std::exception &error) {
            failures.push_back(alias + "/source-list: " + error.what());
        }
    }
    for (const auto &message : failures)
        std::cerr << "FAIL " << message << '\n';
    std::cout << "Required local alias/public size " << names << "/2; source list faults " << allocation_faults
              << "/2\n";
    return names == 2 && allocation_faults == 2 && failures.empty() ? 0 : 1;
}
