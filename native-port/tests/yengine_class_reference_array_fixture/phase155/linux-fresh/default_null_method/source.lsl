YOption allowall;
class Item {
    public integer n;
    public integer Read() { return this.n; }
}
Item[] values;
integer result;
integer after;
default { state_entry() {
    values = new Item[](1);
    result = values[0].Read();
    after = 1;
} }
