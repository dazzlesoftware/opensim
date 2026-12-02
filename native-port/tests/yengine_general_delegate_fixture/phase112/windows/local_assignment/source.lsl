YOption allowall;
delegate integer Callback(integer x);
integer calls;
integer result;
integer after;
integer before;
integer Work(integer x) {
    calls += 1;
    llSleep(0.1);
    return x + 2;
}
integer Echo(Callback cb) {
    return cb(3);
}
default {
    state_entry() {
        integer scratch = 0;
        scratch = 1;
        Callback bound = Work;
        result = Echo(bound);
        before = scratch;
        after = 1;
    }
}
