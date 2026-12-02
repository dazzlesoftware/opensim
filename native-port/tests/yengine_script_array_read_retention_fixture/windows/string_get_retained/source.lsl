YOption allowall;
string[] a;string result;integer after;integer calls;integer order; string Mix(string first,string second){return first+second;} string Later(){calls++;order=order*10+2;a[0]="new";llSleep(0.1);return "|";} default{state_entry(){a=new string[](1);a[0]="old";result=Mix(a.Get(0),Later());after=1;}}
