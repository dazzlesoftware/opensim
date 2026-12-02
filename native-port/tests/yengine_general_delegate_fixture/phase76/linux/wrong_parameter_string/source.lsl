YOption allowall;
delegate integer Callback(integer x);Callback held;Callback empty;integer args;integer calls;integer result;integer after;integer trace;default{state_entry(){result=held("x");}}