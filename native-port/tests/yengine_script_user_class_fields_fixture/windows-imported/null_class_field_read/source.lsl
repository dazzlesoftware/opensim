YOption allowall;
class Leaf{public integer n;} class Box{public Leaf leaf;} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=a.leaf.n;after=1;}}
