YOption allowall;
class Box{public integer number;public float amount;public string text;public constructor(integer n){number=n;amount=1.25;text="start";}public integer Add(integer n){number+=n;return number;}} Box a; integer result; integer after;
default{state_entry(){a=new Box(7);llSleep(0.1);result=a.Add(5);a.text="done";after=1;}}
