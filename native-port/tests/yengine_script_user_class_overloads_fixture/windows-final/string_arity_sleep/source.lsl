YOption allowall;
integer trace; integer calls; integer after;
class Box{public integer Pick(key n){trace=trace*10+3;calls++;return 33;}public integer Pick(string n,integer extra){trace=trace*10+4;calls++;llSleep(0.1);return 40+extra;}} Box a;integer key_result;integer string_result;
default{state_entry(){a=new Box();key_result=a.Pick((key)"keytext");string_result=a.Pick("text",4);after=1;}}
