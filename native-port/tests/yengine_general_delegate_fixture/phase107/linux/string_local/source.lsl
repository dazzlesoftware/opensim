YOption allowall;
delegate string Callback(string x);
string result;
integer calls;
integer after;
string Work(string x) {
    calls += 1;
    llSleep(0.1);
    return x;
}
default {
    state_entry() {
        Callback bound = Work;
        result = bound("hello");
        after = 1;
    }
}
