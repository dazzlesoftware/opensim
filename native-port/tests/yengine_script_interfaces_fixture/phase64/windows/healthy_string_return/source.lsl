YOption allowall;
interface Reader{string Read(string x);}class Box:Reader{public string Read(string x):Reader{llSleep(0.1);return x;}}Box a;Reader alias;string result;integer after;default{state_entry(){a=new Box();alias=a;result=alias.Read("11111111-2222-3333-4444-555555555555");after=1;}}
