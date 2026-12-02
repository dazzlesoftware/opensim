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
integer Work(integer x) { calls += 1; llSleep(0.1); return x + 2; }
default { state_entry() {
    values = new Callback[](2);
    arrayAlias = values;
    missing = values[1];
    held = Work;
    values[0] = held;
    alias = arrayAlias.Get(0);
    result = alias(3);
    after = 1;
} }
