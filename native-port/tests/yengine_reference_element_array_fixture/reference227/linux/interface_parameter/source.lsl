YOption allowall;
interface Reader { integer Read(); }
class Item : Reader { public integer Read() : Reader { calls += 1; return 5; } }
Reader[] values;
Reader[] arrayAlias;
Item held;
Reader view;
Reader alias;
Reader missing;
integer result;
integer calls;
integer after;
integer sleeps;
integer Echo(Reader[] items) {
    sleeps += 1;
    llSleep(0.1);
    return items[0].Read();
}
default { state_entry() {
    values = new Reader[](2);
    arrayAlias = values;
    held = new Item();
    view = held;
    values[0] = view;
    missing = values[1];
    alias = values[0];
    result = Echo(values);
    after = 1;
} }
