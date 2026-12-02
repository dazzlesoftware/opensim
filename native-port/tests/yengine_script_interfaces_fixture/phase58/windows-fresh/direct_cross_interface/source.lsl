YOption allowall;
interface Reader{integer Read();}interface Writer{integer Write();}class Box:Reader,Writer{public integer Read():Reader{return 3;}public integer Write():Writer{return 4;}}Box a;Reader reader;Writer writer;integer result;integer after;default{state_entry(){a=new Box();reader=a;llSleep(0.1);writer=(Writer)reader;result=writer.Write();after=1;}}
