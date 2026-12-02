YOption allowall;
class Item {
    public integer n;
    public integer Read() { calls += 1; return this.n; }
}
Item[] arrayAlias;
Item held;
Item alias;
Item missing;
integer result;
integer calls;
integer after;
default { state_entry() {
    Item[] local = new Item[](2);
    arrayAlias = local;
    held = new Item();
    held.n = 5;
    local[0] = held;
    missing = local[1];
    alias = local[0];
    llSleep(0.1);
    result = local[0].Read();
    after = 1;
} }
