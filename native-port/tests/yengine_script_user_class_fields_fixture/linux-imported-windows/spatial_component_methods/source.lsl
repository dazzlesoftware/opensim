YOption allowall;
class Box{public vector v;public rotation r;public integer Change(){this.v.x=2;this.v.y+=3;this.r.s=4;this.r.x+=5;return (integer)(this.v.x+this.v.y+this.r.s+this.r.x);}} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=a.Change();after=1;}}
