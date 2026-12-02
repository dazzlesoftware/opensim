YOption allowall;
interface Reader { integer Read(); }
class Item : Reader { public integer Read() : Reader { calls += 1; return 5; } }
Reader[] values;
integer result;
integer calls;
integer after;
integer sleeps;
default { state_entry() {
    values = new Reader[](1);
    result = values[0].Read();
    after = 1;
} }
