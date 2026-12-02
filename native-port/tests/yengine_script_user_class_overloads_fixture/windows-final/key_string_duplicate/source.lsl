YOption allowall;
integer trace; integer calls; integer after;
class Box{public integer Pick(key n){trace=trace*10+3;calls++;llSleep(0.1);return 33;}public integer Pick(string n){trace=trace*10+4;calls++;return 44;}} Box a;integer key_result;integer string_result;
default{state_entry(){a=new Box();string_result=a.Pick("text");key_result=a.Pick((key)"keytext");after=1;}}
