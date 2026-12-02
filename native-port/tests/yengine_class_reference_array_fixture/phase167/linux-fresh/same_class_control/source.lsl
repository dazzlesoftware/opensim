YOption allowall;
class Gadget { public integer Read() { return 5; } }
class Other { public integer Read() { return 6; } }
Gadget target; Gadget alias; integer result; integer after; default {state_entry(){target = new Gadget(); alias = target; llSleep(0.1); result = alias.Read(); after = 1;}}