YOption allowall;
delegate integer Callback(integer x);
Callback[] values;
Callback[] arrayAlias;
Callback held;
Callback alias;
Callback missing;
integer result;
integer calls;
integer after;
integer sleeps;
integer Work(integer x) { calls += 1; return x + 2; }
integer Echo(Callback[] items) {
    sleeps += 1;
    llSleep(0.1);
    return items[0](3);
}
default { state_entry() {
    values = new Callback[](2);
    arrayAlias = values;
    held = Work;
    values[0] = held;
    missing = values[1];
    alias = values[0];
    result = Echo(values);
    after = 1;
} }
