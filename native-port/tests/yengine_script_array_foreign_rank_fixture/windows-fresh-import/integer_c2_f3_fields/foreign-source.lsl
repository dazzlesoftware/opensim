YOption allowall;
integer[,,] input;
default{state_entry(){input=new integer[,,](2,3,4);input[0,0,0]=11;llSleep(0.1);}}
