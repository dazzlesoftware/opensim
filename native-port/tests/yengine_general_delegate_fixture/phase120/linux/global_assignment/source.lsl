YOption allowall;
delegate key Callback(key x);
Callback held;
key input;
key result;
integer calls;
integer after;
integer before;
key Work(key x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
default {
    state_entry() {
        input = "11111111-2222-3333-4444-555555555555";
        held = Work;
        before = 1;
        result = held(input);
        after = 1;
    }
}
