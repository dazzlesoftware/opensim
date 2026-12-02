void route(const std::filesystem::path &folder, const std::string &name, unsigned mode,
           const YEngineObjectCode *override_object = nullptr) {
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto source = read(folder / "source.lsl");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Genuine retention source rejected");
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    auto owner = vm->checkpoint()->script_instance_owner;
    if (mode == 3) {
        const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
        const auto object = override_object ? std::optional<YEngineObjectCode>(*override_object)
                                            : decode_yengine_object_code(bytes(read(folder / "original.yobj")));
        check(snapshot && object &&
                  vm->restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
              "Original source-bound retention import rejected");
        check(sleeps == 0, "Import executed source API");
    } else {
        bool captured = false;
        for (unsigned step = 0; step < 10000; ++step) {
            const auto result = vm->run(1);
            check(result.error.empty() && result.status != LslRunStatus::Idle, "Source failed before Sleep");
            if (result.status == LslRunStatus::Sleeping) {
                captured = true;
                break;
            }
        }
        check(captured && sleeps == 1, "Missing/replayed source Sleep");
        retained_state(*vm, metadata.get("initial"), name, owner, true);
        if (mode == 1 || mode == 2) {
            const auto cp = mode == 1 ? vm->checkpoint() : vm->persistent_checkpoint();
            check(cp.has_value(), "Retained graph checkpoint unavailable");
            const auto wire = mode == 1 ? encode_lsl_checkpoint(*cp) : encode_persistent_lsl_checkpoint(*cp);
            const auto decoded = decode_lsl_checkpoint(wire);
            check(decoded.has_value(), "Retained graph checkpoint decode failed");
            if (mode == 1)
                check(encode_lsl_checkpoint(*decoded) == wire, "Internal graph bytes changed");
            vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
            const auto receiving = vm->checkpoint()->script_instance_owner;
            check(receiving != owner && vm->restore_checkpoint(*decoded), "Receiving restore failed");
            owner = receiving;
        }
    }
    retained_state(*vm, metadata.get(mode >= 2 ? "after_load" : "initial"), name, owner, true);
    const auto previous_sleeps = sleeps;
    clock += 100000000;
    bool idle = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm->run(1);
        check(result.error.empty() && result.status != LslRunStatus::Sleeping && sleeps == previous_sleeps,
              "Resume fault or replayed Sleep");
        if (result.status == LslRunStatus::Idle) {
            idle = true;
            break;
        }
    }
    check(idle, "Resume execution bound");
    retained_state(*vm, metadata.get(mode >= 2 ? "final" : "live_resume"), name, owner, false);
    check(vm->run(1).status == LslRunStatus::Idle && sleeps == previous_sleeps, "Completed source replayed");
}
