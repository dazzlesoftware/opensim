YOption allowall;
delegate float Callback(float x);
class Holder {
    public Callback held;
}
float result;
integer calls;
integer after;
Holder h;
float Work(float x) {
    calls += 1;
    llSleep(0.1);
    return x + 0.5;
}
default {
    state_entry() {
        h = new Holder();
        h.held = Work;
        result = h.held(1.25);
        after = 1;
    }
}
