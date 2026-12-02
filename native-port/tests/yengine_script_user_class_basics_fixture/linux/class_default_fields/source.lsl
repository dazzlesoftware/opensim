YOption allowall;
class Box{public integer n;public float f;public string s;public key k;public object o;public list l;} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=a.n;after=1;}}
