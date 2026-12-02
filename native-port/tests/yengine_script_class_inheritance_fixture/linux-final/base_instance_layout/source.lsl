YOption allowall;
class Base{public integer n;public constructor(integer x){n=x;}}class Derived:Base{public integer m;public constructor(integer x):base(x){m=x+1;}}Base root;Derived a;Base alias;integer result;integer after;default{state_entry(){root=new Base(2);a=new Derived(4);alias=a;llSleep(0.1);result=root.n+alias.n+a.m;after=1;}}
