YOption allowall;
object[] input; object backing; object got; integer same; integer after;
default{state_entry(){input=new object[](6);input[0]=1;input[1]=2.5;input[2]="s";input[3]=(key)"11111111-2222-3333-4444-555555555555";input[4]=<1,2,3>;input[5]=ZERO_ROTATION;backing=input.obj;got=input[0];same=(got==input[0]);llSleep(0.1);after=1;}}
