YOption allowall;
delegate integer Callback(integer x);
Callback[] arrayAlias;
Callback held;
Callback alias;
Callback missing;
integer result;
integer calls;
integer after;
integer sleeps;
integer Work(integer x) { calls += 1; return x + 2; }
default { state_entry() {
    Callback[] local = new Callback[](2);
    arrayAlias = local;
    held = Work;
    local[0] = held;
    missing = local[1];
    alias = local[0];
    sleeps += 1;
    llSleep(0.1);
    result = local[0](3);
    after = 1;
} }
