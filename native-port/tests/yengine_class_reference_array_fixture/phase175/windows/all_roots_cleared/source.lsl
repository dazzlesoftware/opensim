YOption allowall;
class Item { public integer n; }
integer made;
integer seen;
integer result;
integer after;
Item[] Make() {
    made += 1;
    Item[] created = new Item[](1);
    created[0] = new Item();
    created[0].n = 5;
    return created;
}
Item[] values;
Item[] arrayAlias;
integer Echo(Item[] items) { seen = items[0].n; Item[] empty; items = empty; values = empty; arrayAlias = empty; llSleep(0.1); return seen; }
default { state_entry() { values = Make(); arrayAlias = values; result = Echo(values); after = 1; } }
