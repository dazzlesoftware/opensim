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
integer Echo(Item[] items) { seen = items[0].n; Item[] empty; items = empty; llSleep(0.1); return seen; }
default { state_entry() { result = Echo(Make()); after = 1; } }
