YOption allowall;
class Unused { public integer marker; }
delegate key Callback(key x);
Callback held = Work;
key input = "11111111-2222-3333-4444-555555555555";
key result;
integer calls;
integer after;
key Work(key x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
default {
    state_entry() {
        result = held(input);
        after = 1;
    }
}
