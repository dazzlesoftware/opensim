YOption allowall;
delegate integer Callback(integer x);
class Holder {
    public Callback held;
}
Holder h;
Holder emptyHolder;
Callback empty;
integer calls;
integer otherCalls;
integer result;
integer after;
integer Work(integer x) {
    calls += 1;
    Holder replacement = new Holder();
    replacement.held = empty;
    h = replacement;
    llSleep(0.1);
    return x + 2;
}
integer Other(integer x) {
    otherCalls += 1;
    llSleep(0.1);
    return x + 9;
}
default {
    state_entry() {
        h = new Holder();
        h.held = Work;
        result = h.held(3);
        after = 1;
    }
}
