YOption allowall;
class Item { public integer n; }
Item[] values;
Item[] arrayAlias;
Item elementAlias;
integer result;
integer calls;
integer after;
integer Leaf(Item[] items) {
    calls += 1;
    llSleep(0.1);
    return items[0].n;
}
integer Forward(Item[] items) {
    return Leaf(items);
}
default { state_entry() {
    values = new Item[](1);
    arrayAlias = values;
    values[0] = new Item();
    values[0].n = 5;
    elementAlias = values[0];
    result = Forward(values);
    after = 1;
} }
