YOption allowall;
class Gadget {
    public integer n;
    public integer Read() { calls += 1; llSleep(0.1); return this.n; }
}
Gadget[] values;
Gadget[] arrayAlias;
Gadget held;
Gadget alias;
Gadget missing;
integer result;
integer calls;
integer after;
default { state_entry() {
    values = new Gadget[](2);
    arrayAlias = values;
    missing = values[1];
    held = new Gadget();
    held.n = 5;
    values[0] = held;
    alias = arrayAlias.Get(0);
    result = alias.Read();
    after = 1;
} }
