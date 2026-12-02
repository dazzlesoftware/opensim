YOption allowall;
interface Reader { integer Read(); }
class Item : Reader { public integer Read() : Reader { calls += 1; return 5; } }
Reader[][] values;
Reader[][] arrayAlias;
Reader[] child;
Reader[] childAlias;
Reader[] missingChild;
Item held;
Reader view;
Reader alias;
Reader missing;
integer flat;
integer total;
integer result;
integer calls;
integer after;
integer sleeps;
default { state_entry() {
    values = new Reader[][](3);
    arrayAlias = values;
    child = new Reader[](2);
    values[0] = child;
    values.Set(1,child);
    childAlias = arrayAlias.Get(0);
    missingChild = values[2];
    held = new Item();
    view = held;
    child[1] = view;
    alias = childAlias.Get(1);
    missing = child[0];
    flat = values.Index(1);
    total = values.Length;
    sleeps += 1;
    llSleep(0.1);
    result = alias.Read();
    after = 1;
} }
