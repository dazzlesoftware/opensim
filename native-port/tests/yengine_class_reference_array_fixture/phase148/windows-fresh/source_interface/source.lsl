YOption allowall;
interface Reader { integer Read(); }
class Item : Reader {
    public integer Read() : Reader { calls += 1; llSleep(0.1); return 5; }
}
Reader[] values;
Reader[] arrayAlias;
Item held;
Reader view;
Reader alias;
Reader missing;
integer result;
integer calls;
integer after;
default { state_entry() {
    values = new Reader[](2);
    arrayAlias = values;
    missing = values[1];
    held = new Item();
    view = held;
    values[0] = view;
    alias = arrayAlias.Get(0);
    result = alias.Read();
    after = 1;
} }
