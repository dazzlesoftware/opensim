YOption allowall;
vector[] input; vector[] alias; vector result_input; vector result_alias; integer index_count; integer right_count; integer order; integer after;
integer Index(){index_count++;order=order*10+1;return 0;}
vector Right(){right_count++;order=order*10+2;input=new vector[](1);input[0]=<100,200,300>;llSleep(0.1);return <1,2,3>;}
default{state_entry(){input=new vector[](1);input[0]=<4,5,6>;alias=input;input[Index()]+=Right();result_input=input[0];result_alias=alias[0];after=1;}}
