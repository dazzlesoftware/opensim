YOption allowall;
delegate vector Callback(vector x);
vector result;
integer calls;
integer picks;
integer after;
vector Work(vector x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
Callback Pick() {
    picks += 1;
    Callback bound = Work;
    return bound;
}
default {
    state_entry() {
        result = Pick()(<1.0, 2.0, 3.0>);
        after = 1;
    }
}
