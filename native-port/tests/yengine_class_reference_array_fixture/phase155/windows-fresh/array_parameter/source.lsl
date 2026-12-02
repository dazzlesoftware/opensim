YOption allowall;
class Item {
    public integer n;
    public integer Read() { calls += 1; return this.n; }
}
Item[] values;
Item[] arrayAlias;
Item held;
Item alias;
Item missing;
integer result;
integer calls;
integer after;
integer Echo(Item[] items) {
    llSleep(0.1);
    return items[0].Read();
}
default { state_entry() {
    values = new Item[](2);
    arrayAlias = values;
    held = new Item();
    held.n = 5;
    values[0] = held;
    missing = values[1];
    alias = values[0];
    result = Echo(values);
    after = 1;
} }
