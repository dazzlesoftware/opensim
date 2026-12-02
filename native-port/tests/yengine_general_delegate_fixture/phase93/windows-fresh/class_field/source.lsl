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
class Holder {
    public Callback held;
}
Holder h;
default {
    state_entry() {
        h = new Holder();
        h.held = Work;
        result = h.held(3);
        after = 1;
    }
}
