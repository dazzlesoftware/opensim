YOption allowall;
class Item { public integer n; }
Item[] firstArray;
Item[] secondArray;
Item[] thirdArray;
Item firstAlias;
Item secondAlias;
Item thirdAlias;
integer result;
integer calls;
integer after;
integer Echo(Item[] first, Item[] second, Item[] third) {
    calls += 1;
    llSleep(0.1);
    return first[0].n + second[0].n + third[0].n;
}
default { state_entry() {
    firstArray = new Item[](1);
    firstArray[0] = new Item();
    firstArray[0].n = 5;
    secondArray = new Item[](1);
    secondArray[0] = new Item();
    secondArray[0].n = 7;
    thirdArray = new Item[](1);
    thirdArray[0] = new Item();
    thirdArray[0].n = 11;
    firstAlias = firstArray[0];
    secondAlias = secondArray[0];
    thirdAlias = thirdArray[0];
    result = Echo(firstArray, secondArray, thirdArray);
    after = 1;
} }
