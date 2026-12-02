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
default {
    state_entry() {
        Callback bound = Work;
        result = bound([1, "item"]);
        after = 1;
    }
}
