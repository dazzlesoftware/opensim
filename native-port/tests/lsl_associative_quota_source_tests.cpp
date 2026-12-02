// Draft tests: actual source/native persistence entrypoints, no test-only VM policy.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Assoc = std::shared_ptr<const LslAssociativeArray>;

LslCheckpoint saved(const LslInstance &vm) {
    auto cp = vm.checkpoint();
    check(cp.has_value(), "Quota source checkpoint unavailable");
    return *cp;
}

LslHost host(std::int64_t &clock, std::int32_t limit) {
    LslHost h;
    h.heap_limit_bytes = limit;
    h.clock_ticks = h.monotonic_ticks = [&clock] { return clock; };
    return h;
}

std::shared_ptr<const LslProgram> compile(const std::string &source) {
    const auto result = compile_lsl(source);
    std::string errors;
    for (const auto &d : result.diagnostics)
        errors += d.message + " ";
    check(bool(result), "Quota source rejected: " + errors);
    return result.program;
}

std::string source(const std::string &setup, const std::string &operation) {
    return "YOption allowall;\narray a;array alias;object boxed;integer phase;integer "
           "after;\ndefault{state_entry(){alias=a;boxed=(object)a;" +
           setup + "llSleep(0.1);" + operation + "after=1;}}";
}

void aliases(const LslCheckpoint &cp, std::int32_t own, std::size_t count) {
    check(cp.globals.size() == 5, "Quota source global inventory differs");
    const auto a = std::get<Assoc>(cp.globals[0]);
    check(a && a->own_heap == own && a->entries.size() == count, "Quota associative state/ownledger differs");
    check(std::get<Assoc>(cp.globals[1]) == a && std::get<Assoc>(cp.globals[2]) == a, "Quota source aliases split");
    check(cp.arrays_heap_usage && *cp.arrays_heap_usage == 8 && cp.locals_heap_usage && *cp.locals_heap_usage == 0,
          "Associative ownledger incorrectly aggregated into scalarheap");
}

void construction_and_locals() {
    const auto program = compile(source("", ""));
    for (int limit : {71, 72}) {
        std::int64_t clock = 100000000;
        LslInstance vm(program, {}, host(clock, limit));
        const auto result = vm.run(10000);
        if (limit == 71)
            check(result.status == LslRunStatus::Faulted &&
                      result.error.find("newtotal=72, limit=71") != std::string::npos,
                  "Constructor didnot enforce own64+global8");
        else {
            check(result.status == LslRunStatus::Sleeping, "Exact constructor quota rejected");
            aliases(saved(vm), 64, 0);
            check(vm.heap_bytes_used() == 8, "Constructor own64 wasaggregated");
        }
    }
    const auto local = compile("YOption allowall;array a;integer phase;integer after;default{state_entry(){object "
                               "local=\"12345678\";array second;phase=xmrHeapUsed();llSleep(0.1);after=phase;}}");
    std::int64_t clock = 100000000;
    LslInstance vm(local, {}, host(clock, 72));
    const auto result = vm.run(10000);
    check(result.status == LslRunStatus::Sleeping && result.error.empty(),
          "Own64 admission incorrectly included retainedlocal16");
    const auto cp = saved(vm);
    check(cp.globals.size() == 3 && std::get<std::int32_t>(cp.globals[1]) == 24 && vm.heap_bytes_used() == 24,
          "Localsignored probe didnot retainreal16byte localObject");
}

struct Operation {
    std::string name, setup, operation;
    std::int32_t before, after, limit;
    std::size_t before_count, after_count;
    bool accepted;
};

void mutation_boundary(const Operation &op) {
    std::int64_t clock = 100000000;
    const auto program = compile(source(op.setup, op.operation));
    LslInstance vm(program, {}, host(clock, 100000000));
    check(vm.run(10000).status == LslRunStatus::Sleeping, op.name + ": setupdidnotsuspend");
    const auto before = saved(vm);
    aliases(before, op.before, op.before_count);
    check(vm.heap_bytes_used() == 8, "Quota setupscalarheap differs");
    vm.set_heap_limit_bytes(op.limit);
    check(vm.heap_bytes_used() == 8, "Hostlimit update changedscriptledger");
    clock += before.sleep_remaining + 1;
    const auto result = vm.run(10000);
    if (op.accepted) {
        check(result.status == LslRunStatus::Idle && result.error.empty(),
              op.name + ": exactquota operation rejected: " + result.error);
        const auto after = saved(vm);
        aliases(after, op.after, op.after_count);
        check(std::get<std::int32_t>(after.globals[4]) == 1, "Successful operation didnotreach aftermarker");
    } else {
        check(result.status == LslRunStatus::Faulted &&
                  result.error.find("newtotal=" + std::to_string(op.after + 8) +
                                    ", limit=" + std::to_string(op.limit)) != std::string::npos,
              op.name + ": expected originalquota failure missing: " + result.error);
        check(vm.heap_bytes_used() == 8, "Rejected source operation changedscalarheap");
        // Faulted LslInstance cannot checkpoint. Full postfailure dictionary/ownledger
        // atomicity is separately established by direct API controls/original oracle;
        // this source check proves normal entrypoint admission, exact bound and stop.
    }
}

void operations() {
    for (const auto &op :
         std::vector<Operation>{{"insert_reject", "", "a[\"k\"]=7;", 64, 70, 77, 0, 1, false},
                                {"insert_exact", "", "a[\"k\"]=7;", 64, 70, 78, 0, 1, true},
                                {"replace_reject", "a[\"k\"]=7;", "a[\"k\"]=\"long\";", 70, 74, 81, 1, 1, false},
                                {"replace_exact", "a[\"k\"]=7;", "a[\"k\"]=\"long\";", 70, 74, 82, 1, 1, true},
                                {"remove_reject", "a[\"k\"]=\"long\";", "a[\"k\"]=undef;", 74, 64, 71, 1, 0, false},
                                {"remove_exact", "a[\"k\"]=\"long\";", "a[\"k\"]=undef;", 74, 64, 72, 1, 0, true},
                                {"clear_reject", "a[\"k\"]=7;", "alias.clear();", 70, 64, 71, 1, 0, false},
                                {"clear_exact", "a[\"k\"]=7;", "alias.clear();", 70, 64, 72, 1, 0, true},
                                {"clear_empty_reject", "", "alias.clear();", 64, 64, 71, 0, 0, false},
                                {"clear_empty_exact", "", "alias.clear();", 64, 64, 72, 0, 0, true}})
        mutation_boundary(op);
}

void receiving_external_limits() {
    const auto program = compile(source("a[\"k\"]=7;", ""));
    std::int64_t clock = 100000000;
    LslInstance producer(program, {}, host(clock, 100000000));
    check(producer.run(10000).status == LslRunStatus::Sleeping, "Restorequota producerdidnotsuspend");
    const auto persistent = producer.persistent_checkpoint();
    check(persistent.has_value(), "Actualnative persistententrypoint unavailable");
    const auto wire = encode_persistent_lsl_checkpoint(*persistent);
    const auto decoded = decode_lsl_checkpoint(wire);
    check(decoded.has_value(), "Nativeexternal quota payload rejected");
    for (int limit : {69, 70, 78}) {
        LslInstance receiving(program, {}, host(clock, limit));
        const auto before = encode_lsl_checkpoint(saved(receiving));
        const bool accepted = receiving.restore_checkpoint(*decoded);
        // This is nativeexternal persistence receiving-policy acceptance, grounded in
        // original baseMigrateIn phase evidence. It is NOT an original-source import.
        check(accepted == (limit >= 70), "Externalreceiving limit didnotmatch originalphase own70 boundary");
        if (!accepted) {
            check(encode_lsl_checkpoint(saved(receiving)) == before, "Rejectednative restore changedreceivingVM");
            continue;
        }
        const auto cp = saved(receiving);
        aliases(cp, 70, 1);
        check(receiving.heap_bytes_used() == 8, "Externalrestore aggregatedassociative own70");
        clock += cp.sleep_remaining + 1;
        const auto result = receiving.run(10000);
        check(result.status == LslRunStatus::Idle && result.error.empty(),
              "Acceptedlowquota externalrestore couldnotresume without newallocation");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expectedfrozen phase48helper directory");
        check(framework::sha256_hex(read(std::filesystem::path(argv[1]) / "verification.json")) ==
                  "f619cc18fdb5421f0223bdfdfc092e6348906c05264a5088bbc7649081d3f7d0",
              "Originalquota proof changed");
        construction_and_locals();
        operations();
        receiving_external_limits();
        std::cout << "Actualsource quota andnativeexternal receivingcontrols; finalizer/naturalGCnotclaimed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
