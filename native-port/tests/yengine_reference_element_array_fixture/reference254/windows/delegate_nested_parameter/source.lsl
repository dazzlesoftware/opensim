YOption allowall;
delegate integer Callback(integer x);
Callback[][] values;
Callback[][] arrayAlias;
Callback[] child;
Callback[] childAlias;
Callback[] missingChild;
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
integer Echo(Callback[][] items) {
    sleeps += 1;
    llSleep(0.1);
    return items[1][1](3);
}
default { state_entry() {
    values = new Callback[][](3);
    arrayAlias = values;
    child = new Callback[](2);
    values[0] = child;
    values.Set(1,child);
    childAlias = arrayAlias.Get(0);
    missingChild = values[2];
    held = Work;
    child[1] = held;
    alias = childAlias.Get(1);
    missing = child[0];
    flat = values.Index(1);
    total = values.Length;
    result = Echo(values);
    after = 1;
} }
