YOption allowall;
delegate float Callback(float x, integer n);
float result;
integer calls;
integer after;
float Work(float x, integer n) {
    calls += 1;
    llSleep(0.1);
    return x + n;
}
default {
    state_entry() {
        Callback bound = Work;
        result = bound(1.25, 2);
        after = 1;
    }
}
