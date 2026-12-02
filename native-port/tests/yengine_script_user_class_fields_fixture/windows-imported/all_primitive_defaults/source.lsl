YOption allowall;
class Box{public integer n;public float f;public char c;public vector v;public rotation r;public string s;public key k;public list l;public object o;} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=a.n;after=1;}}
