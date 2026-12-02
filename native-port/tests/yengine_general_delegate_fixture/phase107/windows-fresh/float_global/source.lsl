YOption allowall;
delegate float Callback(float x);
Callback held;
float result;
integer calls;
integer after;
float Work(float x) {
    calls += 1;
    llSleep(0.1);
    return x + 0.5;
}
default {
    state_entry() {
        held = Work;
        result = held(1.25);
        after = 1;
    }
}
