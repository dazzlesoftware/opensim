YOption allowall;
delegate rotation Callback(rotation x);
Callback held;
rotation result;
integer calls;
integer after;
rotation Work(rotation x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
default {
    state_entry() {
        held = Work;
        result = held(<0.0, 0.0, 0.0, 1.0>);
        after = 1;
    }
}
