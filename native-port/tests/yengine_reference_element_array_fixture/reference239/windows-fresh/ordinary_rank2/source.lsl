YOption allowall;
class Item { public integer n; public integer Read() { calls += 1; return this.n; } }
Item[,] values;
Item[,] arrayAlias;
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
    values = new Item[,](2,3);
    arrayAlias = values;
    held = new Item();
    held.n = 5;
    values[1,2] = held;
    missing = values[0,0];
    alias = arrayAlias.Get(1,2);
    flat = values.Index(1,2);
    total = values.Length;
    sleeps += 1;
    llSleep(0.1);
    result = alias.Read();
    after = 1;
} }
