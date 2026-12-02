YOption allowall;
interface Reader { integer Read(); }
class Item : Reader { public integer Read() : Reader { calls += 1; return 5; } }
class Holder { public Reader[,] values; }
Holder holder;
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
    holder = new Holder();
    holder.values = new Reader[,](2,3);
    arrayAlias = holder.values;
    held = new Item();
    view = held;
    holder.values[1,2] = view;
    alias = arrayAlias.Get(1,2);
    missing = holder.values[0,0];
    flat = holder.values.Index(1,2);
    total = holder.values.Length;
    sleeps += 1;
    llSleep(0.1);
    result = holder.values[1,2].Read();
    after = 1;
} }
