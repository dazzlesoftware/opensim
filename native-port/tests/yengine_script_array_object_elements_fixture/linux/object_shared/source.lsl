YOption allowall;
object[] input; object backing; object text="same"; list stuff=[1,"x"]; integer[] child; object first; object second; integer same; integer after;
default{state_entry(){input=new object[](6);child=new integer[](2);input[0]=text;input[1]=text;input[2]=stuff;input[3]=stuff;input[4]=child;input[5]=child;backing=input.obj;first=input[0];second=input[1];same=(first==second);llSleep(0.1);after=(input[4]==input[5]);}}
