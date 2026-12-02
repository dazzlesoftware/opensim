YOption allowall;
class Item {
    public integer n;
    public integer Read() { calls += 1; llSleep(0.1); return this.n; }
}
Item[] values;
Item[] arrayAlias;
Item held;
Item alias;
Item missing;
integer result;
integer calls;
integer after;
default { state_entry() {
    values = new Item[](2);
    arrayAlias = values;
    missing = values[1];
    held = new Item();
    held.n = 5;
    values[0] = held;
    alias = arrayAlias.Get(0);
    result = alias.Read();
    after = 1;
} }
