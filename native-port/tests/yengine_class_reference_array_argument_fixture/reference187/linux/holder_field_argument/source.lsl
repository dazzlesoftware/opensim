YOption allowall;
class Item { public integer n; }
class Holder { public Item[] values; }
Holder holder;
Item[] arrayAlias;
Item elementAlias;
integer result;
integer calls;
integer after;
integer Echo(Item[] items) { calls += 1; llSleep(0.1); return items[0].n; }
default { state_entry() {
    holder = new Holder();
    holder.values = new Item[](1);
    arrayAlias = holder.values;
    holder.values[0] = new Item();
    holder.values[0].n = 5;
    elementAlias = holder.values[0];
    result = Echo(holder.values);
    after = 1;
} }
