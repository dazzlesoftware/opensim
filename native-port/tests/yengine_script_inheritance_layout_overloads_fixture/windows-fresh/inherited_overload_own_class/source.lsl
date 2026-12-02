YOption allowall;
class Leaf{}class Base{public integer Pick(integer x){return x+10;}}class Derived:Base{public integer Pick(Leaf leaf){llSleep(0.1);return 20;}}Derived a;Leaf leaf;integer before;integer result;integer after;default{state_entry(){a=new Derived();leaf=new Leaf();before=a.Pick(3);result=a.Pick(leaf);after=1;}}
