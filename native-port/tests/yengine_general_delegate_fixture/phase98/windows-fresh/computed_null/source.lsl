YOption allowall;
delegate integer Callback(integer x);
integer calls;
integer otherCalls;
integer result;
integer after;
integer picks;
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
Callback Pick() {
    picks += 1;
    Callback bound = Work;
    return bound;
}
default {
    state_entry() {
        result = Pick()(3);
        after = 1;
    }
}
