YOption allowall;
class Item {
    public integer n;
    public integer Read() { calls += 1; return this.n; }
}
class Holder { public Item[] values; }
Holder holder;
Item[] arrayAlias;
Item held;
Item alias;
Item missing;
integer result;
integer calls;
integer after;
default { state_entry() {
    holder = new Holder();
    holder.values = new Item[](2);
    arrayAlias = holder.values;
    held = new Item();
    held.n = 5;
    holder.values[0] = held;
    missing = holder.values[1];
    alias = holder.values[0];
    llSleep(0.1);
    result = holder.values[0].Read();
    after = 1;
} }
