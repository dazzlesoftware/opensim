YOption allowall;
interface Reader { integer Read(); }
class Item : Reader { public integer Read() : Reader { calls += 1; return 5; } }
Reader[] arrayAlias;
Item held;
Reader view;
Reader alias;
Reader missing;
integer result;
integer calls;
integer after;
integer sleeps;
default { state_entry() {
    Reader[] local = new Reader[](2);
    arrayAlias = local;
    held = new Item();
    view = held;
    local[0] = view;
    missing = local[1];
    alias = local[0];
    sleeps += 1;
    llSleep(0.1);
    result = local[0].Read();
    after = 1;
} }
