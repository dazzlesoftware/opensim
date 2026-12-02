YOption allowall;
class Base{public integer n=1;}class Left:Base{public integer l=2;}class Right:Base{public integer r=3;public integer s=4;}Base root;Left a;Right b;integer result;integer after;default{state_entry(){root=new Base();a=new Left();b=new Right();llSleep(0.1);result=root.n+a.n+a.l+b.n+b.r+b.s;after=1;}}
