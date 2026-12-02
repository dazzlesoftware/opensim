YOption allowall;
delegate void Callback(integer x);
Callback held;
integer calls;
integer seen;
integer after;
void Work(integer x) {
    calls += 1;
    seen = x;
    llSleep(0.1);
    return;
}
default {
    state_entry() {
        held = Work;
        held(3);
        after = 1;
    }
}
