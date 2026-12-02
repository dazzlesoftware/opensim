YOption allowall;
delegate integer Callback(integer x);
Callback[] values;
integer result;
integer calls;
integer after;
integer sleeps;
integer Work(integer x) { calls += 1; return x + 2; }
default { state_entry() {
    values = new Callback[](1);
    result = values[0](3);
    after = 1;
} }
