YOption allowall;
interface Reader { integer Read(); }
class Item : Reader { public integer Read() : Reader { calls += 1; return 5; } }
Reader[,] values;
Reader[,] arrayAlias;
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
    values = new Reader[,](2,3);
    arrayAlias = values;
    held = new Item();
    view = held;
    values[1,2] = view;
    missing = values[0,0];
    alias = arrayAlias.Get(1,2);
    flat = values.Index(1,2);
    total = values.Length;
    sleeps += 1;
    llSleep(0.1);
    result = alias.Read();
    after = 1;
} }
