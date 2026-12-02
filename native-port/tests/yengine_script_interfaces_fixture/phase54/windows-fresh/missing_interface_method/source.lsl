YOption allowall;
interface Reader{integer Read();}class Box:Reader{}Box a;default{state_entry(){a=new Box();}}
