YOption allowall;
delegate integer Callback(integer x);
integer calls;
integer otherCalls;
integer result;
integer after;
integer Work(integer x) {
    calls += 1;
    llSleep(0.1);
    return x + 2;
}
integer Other(integer x) {
    otherCalls += 1;
    llSleep(0.1);
    return x + 9;
}
integer Echo(Callback cb) {
    return cb(3);
}
default {
    state_entry() {
        Callback bound = Work;
        result = Echo(bound);
        after = 1;
    }
}
