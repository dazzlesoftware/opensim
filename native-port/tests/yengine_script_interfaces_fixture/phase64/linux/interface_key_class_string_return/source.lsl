YOption allowall;
interface Reader{key Read(string x);}class Box:Reader{public string Read(string x):Reader{return x;}}default{state_entry(){}}
