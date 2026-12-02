YOption allowall;
delegate integer Callback(integer x);
Callback[,] values;
Callback[,] arrayAlias;
Callback held;
Callback alias;
Callback missing;
integer flat;
integer total;
integer result;
integer calls;
integer after;
integer sleeps;
integer Work(integer x) { calls += 1; return x + 2; }
default { state_entry() {
    values = new Callback[,](2,3);
    arrayAlias = values;
    held = Work;
    values[1,2] = held;
    missing = values[0,0];
    alias = arrayAlias.Get(1,2);
    flat = values.Index(1,2);
    total = values.Length;
    sleeps += 1;
    llSleep(0.1);
    result = alias(3);
    after = 1;
} }
