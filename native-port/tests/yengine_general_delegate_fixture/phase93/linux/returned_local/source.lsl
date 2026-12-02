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
integer Echo() {
    Callback cb = Pick();
    return cb(3);
}
default {
    state_entry() {
        result = Echo();
        after = 1;
    }
}
