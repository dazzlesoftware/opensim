YOption allowall;
delegate vector Callback(vector x);
vector result;
integer calls;
integer after;
vector Work(vector x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
default {
    state_entry() {
        Callback bound = Work;
        result = bound(<1.0, 2.0, 3.0>);
        after = 1;
    }
}
