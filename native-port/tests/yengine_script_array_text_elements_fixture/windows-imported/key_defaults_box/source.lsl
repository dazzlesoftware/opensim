YOption allowall;
key[] a; key missing; key result; object boxed; integer after;

default{state_entry(){a=new key[](2);missing=a.Get(0);a.Set(1,(key)"01234567-89ab-cdef-0123-456789abcdef");boxed=a.Get(1);llSleep(0.1);result=a[1];after=1;}}
