YOption allowall;
delegate list Callback(list x);
list result;
integer calls;
integer after;
list Work(list x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
list Echo(Callback cb) {
    return cb([1, "item"]);
}
default {
    state_entry() {
        Callback bound = Work;
        result = Echo(bound);
        after = 1;
    }
}
