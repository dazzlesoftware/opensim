YOption allowall;
class Item { public integer n; }
class Holder { public Item[] values; }
Item[] globalArray;
Holder holder;
Item[] fieldAlias;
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
    globalArray = new Item[](1);
    globalArray[0] = new Item();
    globalArray[0].n = 5;
    holder = new Holder();
    holder.values = new Item[](1);
    fieldAlias = holder.values;
    holder.values[0] = new Item();
    holder.values[0].n = 7;
    firstAlias = globalArray[0];
    secondAlias = holder.values[0];
    result = Echo(globalArray, holder.values);
    after = 1;
} }
