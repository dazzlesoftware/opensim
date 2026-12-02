YOption allowall;
integer[] values;
integer[] arrayAlias;
integer zero;
integer result;
integer calls;
integer after;
integer Read(integer x) { calls += 1; llSleep(0.1); return x; }
default { state_entry() {
    values = new integer[](2);
    arrayAlias = values;
    zero = values[1];
    values[0] = 5;
    result = Read(arrayAlias.Get(0));
    after = 1;
} }
