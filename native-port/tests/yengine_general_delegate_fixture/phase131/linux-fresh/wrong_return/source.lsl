YOption allowall;
delegate Callback(integer x);
Callback held;
integer Work(integer x) {
    return x;
}
default {
    state_entry() {
        held = Work;
        held(3);
    }
}
