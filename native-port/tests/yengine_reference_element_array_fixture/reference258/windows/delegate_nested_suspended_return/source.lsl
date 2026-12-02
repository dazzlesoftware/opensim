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
integer result;
integer calls;
integer after;
integer sleeps;
integer makes;
integer Work(integer x) { calls += 1; return x + 2; }
Callback[][] Make() {
    makes += 1;
    Callback[][] created = new Callback[][](3);
    Callback[] localChild = new Callback[](2);
    child = localChild;
    childAlias = localChild;
    created[0] = localChild;
    created.Set(1,localChild);
    missingChild = created[2];
    held = Work;
    localChild[1] = held;
    alias = localChild.Get(1);
    missing = localChild[0];
    sleeps += 1;
    llSleep(0.1);
    return created;
}
default { state_entry() {
    values = Make();
    arrayAlias = values;
    result = values[1][1](3);
    after = 1;
} }
