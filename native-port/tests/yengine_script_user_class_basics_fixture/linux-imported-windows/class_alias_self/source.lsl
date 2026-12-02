YOption allowall;
class Node{public integer value;public Node next;} Node a; Node alias; integer result; integer after;
default{state_entry(){a=new Node();a.value=9;a.next=a;alias=a;llSleep(0.1);alias.value=17;result=a.next.value;after=1;}}
