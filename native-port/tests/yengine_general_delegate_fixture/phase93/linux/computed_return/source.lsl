YOption allowall;
delegate integer Callback(integer x);
integer calls;
integer result;
integer after;
integer Work(integer x) {
    calls += 1;
    llSleep(0.1);
    return x + 2;
}
Callback Pick() {
    Callback bound = Work;
    return bound;
}
default {
    state_entry() {
        result = Pick()(3);
        after = 1;
    }
}
