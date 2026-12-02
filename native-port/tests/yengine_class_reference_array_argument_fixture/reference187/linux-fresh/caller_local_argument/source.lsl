YOption allowall;
class Item { public integer n; }
Item[] arrayAlias;
Item elementAlias;
integer result;
integer calls;
integer after;
integer Echo(Item[] items) { calls += 1; llSleep(0.1); return items[0].n; }
default { state_entry() {
    Item[] local = new Item[](1);
    arrayAlias = local;
    local[0] = new Item();
    local[0].n = 5;
    elementAlias = local[0];
    result = Echo(local);
    after = 1;
} }
