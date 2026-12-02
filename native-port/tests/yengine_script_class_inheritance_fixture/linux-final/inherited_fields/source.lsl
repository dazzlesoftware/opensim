YOption allowall;
class Base{public integer n;public float f;public constructor(integer x){n=x;f=1.5;}}class Derived:Base{public integer m;public string text;public constructor(integer x):base(x){m=4;text="start";}}Derived a;Base alias;integer result;integer after;default{state_entry(){a=new Derived(3);alias=a;llSleep(0.1);alias.n+=2;a.m+=3;result=alias.n+a.m;a.text="done";after=1;}}
