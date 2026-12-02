YOption allowall;
class Item { public integer n; }
Item[] left;
Item[] right;
Item firstAlias;
Item secondAlias;
integer result;
integer calls;
integer after;
integer Echo(Item[] first, Item[] second) {
    calls += 1;
    llSleep(0.1);
    return first[0].n + second[0].n;
}
default { state_entry() {
    left = new Item[](1);
    left[0] = new Item();
    left[0].n = 5;
    right = new Item[](1);
    right[0] = new Item();
    right[0].n = 7;
    firstAlias = left[0];
    secondAlias = right[0];
    result = Echo(left, right);
    after = 1;
} }
