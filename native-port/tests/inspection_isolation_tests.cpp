// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_fixed_array.hpp"
#include "opensim/script/lsl_runtime.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include <iostream>
#include <stdexcept>

using namespace opensim::script;

namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

std::shared_ptr<const LslProgram> compile(const char *source) {
    const auto result = compile_lsl(source);
    if (!result)
        for (const auto &diagnostic : result.diagnostics)
            std::cerr << diagnostic.line << ':' << diagnostic.column << ' ' << diagnostic.message << '\n';
    check(bool(result), "Inspection control source did not compile");
    return result.program;
}

void finish(LslInstance &vm) {
    for (unsigned attempt = 0; attempt != 128; ++attempt) {
        const auto result = vm.run(64);
        check(result.status != LslRunStatus::Faulted, "Inspection graph source faulted");
        if (result.status == LslRunStatus::Idle)
            return;
    }
    throw std::runtime_error("Inspection graph source did not become idle");
}

std::int32_t integer(const LslValue &value) {
    return std::get<std::int32_t>(unbox_lsl_value(value));
}

void graph_isolation(const LslHost &host) {
    const auto program = compile(R"lsl(
YOption allowall;
class Node {
    public integer n = 9;
    public object back;
}
list left = [7];
list right;
Node root;
object boxed = 7;
object boxAlias;
default {
    state_entry() {
        right = left;
        root = new Node();
        root.back = root;
        boxAlias = boxed;
    }
}
)lsl");
    LslInstance vm(program, {}, host);
    finish(vm);
    const auto before = vm.checkpoint();
    check(before.has_value(), "Healthy checkpoint unavailable");
    auto view = vm.inspect_state();
    check(view.fault.empty() && view.globals.size() == 5, "Healthy diagnostic view invalid");
    check(view.program_hash == before->program_hash, "Diagnostic program identity differs");
    check(view.script_instance_owner == before->script_instance_owner, "Diagnostic owner identity differs");
    const auto left = std::get<std::shared_ptr<const LslList>>(view.globals[0]);
    const auto right = std::get<std::shared_ptr<const LslList>>(view.globals[1]);
    check(left && left == right, "Diagnostic copy lost a shared list alias");
    const auto node = std::get<std::shared_ptr<const LslScriptClass>>(view.globals[2]);
    const auto back = std::get<std::shared_ptr<const LslScriptClass>>(lsl_script_class_field(node, 5, 0));
    check(node && back == node, "Diagnostic copy lost the class self-cycle");
    check(integer(left->items.at(0)) == 7 && integer(lsl_script_class_field(node, 3, 0)) == 9,
          "Unexpected diagnostic graph values");
    const auto box = std::get<std::shared_ptr<const LslObjectBox>>(view.globals[3]);
    const auto box_alias = std::get<std::shared_ptr<const LslObjectBox>>(view.globals[4]);
    check(box && box == box_alias && integer(box->value) == 7, "Diagnostic copy lost a boxed scalar alias");
    left->items[0] = std::int32_t{99};
    lsl_script_class_store_field(node, 3, 0, std::int32_t{88});
    lsl_script_class_store_field(node, 5, 0, LslNullObject{});
    box->value = std::int32_t{99};

    const auto fresh = vm.inspect_state();
    const auto live_list = std::get<std::shared_ptr<const LslList>>(fresh.globals[0]);
    const auto live_node = std::get<std::shared_ptr<const LslScriptClass>>(fresh.globals[2]);
    check(live_list != left && integer(live_list->items.at(0)) == 7, "Mutating inspected list changed live storage");
    check(live_node != node && integer(lsl_script_class_field(live_node, 3, 0)) == 9,
          "Mutating inspected class changed live fields");
    check(std::get<std::shared_ptr<const LslScriptClass>>(lsl_script_class_field(live_node, 5, 0)) == live_node,
          "Mutating inspected class broke the live self-cycle");
    const auto live_box = std::get<std::shared_ptr<const LslObjectBox>>(fresh.globals[3]);
    const auto live_box_alias = std::get<std::shared_ptr<const LslObjectBox>>(fresh.globals[4]);
    check(live_box && live_box != box && live_box == live_box_alias && integer(live_box->value) == 7,
          "Mutating inspected box changed live storage or lost its alias");
    check(fresh.total_heap_bytes == view.total_heap_bytes, "Diagnostic mutation changed the live heap ledger");
}

void fault_inspection(const LslHost &host) {
    const auto program = compile(R"lsl(
YOption allowall;
delegate integer Callback(integer x);
Callback held;
integer before;
integer after;
default {
    state_entry() {
        before = 1;
        after = held(3);
    }
}
)lsl");
    LslInstance vm(program, {}, host);
    std::string fault;
    for (unsigned attempt = 0; attempt != 128; ++attempt) {
        const auto result = vm.run(64);
        if (result.status == LslRunStatus::Faulted) {
            fault = result.error;
            break;
        }
    }
    check(fault == "NullReferenceException: Object reference not set to an instance of an object.",
          "Fault inspection control did not reach the expected null call");
    check(!vm.checkpoint(), "Faulted VM became resumable through checkpoint");
    auto view = vm.inspect_state();
    check(view.fault == fault && view.globals.size() == 3, "Fault diagnostic metadata invalid");
    check(integer(view.globals[1]) == 1 && integer(view.globals[2]) == 0,
          "Fault diagnostic lost retained side effects");
    view.globals[1] = std::int32_t{99};
    check(integer(vm.inspect_state().globals[1]) == 1, "Diagnostic scalar mutation changed faulted VM");
    check(!vm.checkpoint(), "Inspection cleared or resumed the VM fault");
}
} // namespace

int main() {
    try {
        LslHost host;
        host.clock_ticks = host.monotonic_ticks = [] { return 10000000; };
        graph_isolation(host);
        fault_inspection(host);
        collect_lsl_fixed_arrays();
        std::cout << "PASS: detached list/class aliases, live-state isolation, and nonrestorable fault diagnostics\n";
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
