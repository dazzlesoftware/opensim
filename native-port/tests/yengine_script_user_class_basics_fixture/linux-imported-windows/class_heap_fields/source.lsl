YOption allowall;
class Box{public string text;public object boxed;public list items;public constructor(){text="alpha";boxed=" ";items=[1,"xy"];}} Box a;integer after;
default{state_entry(){a=new Box();llSleep(0.1);a.text="longer";a.boxed="zz";a.items=[2,"new"];after=1;}}
