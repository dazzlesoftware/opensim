YOption allowall;
class Item { public integer n; public integer Read() { calls += 1; return this.n; } }
Item[][] values;
Item[][] arrayAlias;
Item[] child;
Item[] childAlias;
Item[] missingChild;
Item held;
Item alias;
Item missing;
integer flat;
integer total;
integer result;
integer calls;
integer after;
integer sleeps;
default { state_entry() {
    values = new Item[][](3);
    arrayAlias = values;
    child = new Item[](2);
    values[0] = child;
    values.Set(1,child);
    childAlias = arrayAlias.Get(0);
    missingChild = values[2];
    held = new Item();
    held.n = 5;
    child[1] = held;
    alias = childAlias.Get(1);
    missing = child[0];
    flat = values.Index(1);
    total = values.Length;
    sleeps += 1;
    llSleep(0.1);
    result = values[1][1].Read();
    after = 1;
} }
