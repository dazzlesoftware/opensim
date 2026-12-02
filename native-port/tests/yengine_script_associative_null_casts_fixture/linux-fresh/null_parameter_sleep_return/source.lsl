YOption allowall;
array a;array returned;integer result;integer after;array Pass(array value){llSleep(0.1);return value;}
default{state_entry(){a=(array)undef;returned=Pass(a);result=((object)returned==undef);after=1;}}
