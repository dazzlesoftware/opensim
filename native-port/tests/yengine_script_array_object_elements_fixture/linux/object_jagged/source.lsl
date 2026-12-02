YOption allowall;
object[][] input; object[] child; object backing; object[] got; integer same; integer after;
default{state_entry(){input=new object[][](2);child=new object[](2);child[0]="nested";input[0]=child;input[1]=child;backing=input.obj;got=input[0];same=(got==child);llSleep(0.1);after=(input[0]==input[1]);}}
