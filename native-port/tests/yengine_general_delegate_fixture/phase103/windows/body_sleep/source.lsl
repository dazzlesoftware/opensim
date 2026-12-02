YOption allowall;
delegate integer Callback(integer x);
integer picks;
integer args;
integer calls;
integer trace;
integer result;
integer after;
integer Work(integer x) {
    calls += 1;
    trace = trace * 10 + 3;
    llSleep(0.1);
    return x + 2;
}
Callback Pick() {
    picks += 1;
    trace = trace * 10 + 1;
    Callback bound = Work;
    return bound;
}
integer Arg() {
    args += 1;
    trace = trace * 10 + 2;
    return 3;
}
default {
    state_entry() {
        result = Pick()(Arg());
        after = 1;
    }
}
