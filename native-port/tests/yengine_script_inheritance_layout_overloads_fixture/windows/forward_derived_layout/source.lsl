YOption allowall;
class Derived:Base{public integer d=4;}class Base{public integer n=3;}Base root;Derived a;integer result;integer after;default{state_entry(){root=new Base();a=new Derived();llSleep(0.1);result=root.n+a.n+a.d;after=1;}}
