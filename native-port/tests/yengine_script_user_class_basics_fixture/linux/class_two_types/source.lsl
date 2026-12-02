YOption allowall;
class Leaf{public integer value;}class Branch{public Leaf child;public constructor(Leaf c){child=c;}public Leaf Get(){return child;}} Branch a;Leaf child;Leaf alias;integer result;integer after;
default{state_entry(){child=new Leaf();child.value=23;a=new Branch(child);llSleep(0.1);alias=a.Get();result=alias.value;after=1;}}
