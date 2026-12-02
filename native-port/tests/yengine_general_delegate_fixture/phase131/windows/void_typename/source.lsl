YOption allowall;
delegate Callback(integer x);
Callback held;
string typeName;
integer calls;
integer seen;
integer after;
Work(integer x) {
    calls += 1;
    seen = x;
    llSleep(0.1);
    return;
}
default {
    state_entry() {
        held = Work;
        typeName = xmrTypeName(held);
        held(3);
        after = 1;
    }
}
