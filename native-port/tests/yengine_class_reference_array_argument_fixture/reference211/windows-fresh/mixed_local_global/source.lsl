YOption allowall;
class Item { public integer n; }
Item[] globalArray;
Item[] localAlias;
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
    Item[] local = new Item[](1);
    localAlias = local;
    local[0] = new Item();
    local[0].n = 5;
    globalArray = new Item[](1);
    globalArray[0] = new Item();
    globalArray[0].n = 7;
    firstAlias = local[0];
    secondAlias = globalArray[0];
    result = Echo(local, globalArray);
    after = 1;
} }
