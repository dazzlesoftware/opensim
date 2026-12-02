YOption allowall;
delegate integer Callback();
Callback held;
integer result;
integer calls;
integer after;
integer Work() {
    calls += 1;
    llSleep(0.1);
    return 7;
}
default {
    state_entry() {
        held = Work;
        result = held();
        after = 1;
    }
}
