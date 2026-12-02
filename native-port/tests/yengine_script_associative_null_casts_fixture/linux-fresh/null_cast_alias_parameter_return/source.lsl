YOption allowall;
array a;array alias;array returned;object input;integer result;integer after;array Pass(array value){return value;}
default{state_entry(){a=(array)input;alias=a;returned=Pass(alias);llSleep(0.1);result=((object)a==undef)&&((object)alias==undef)&&((object)returned==undef);after=1;}}
