YOption allowall;
class Gadget { public integer Read() { return 5; } }
class Other { public integer Read() { return 6; } }
Other wrong; integer Take(Gadget value){return 1;} default {state_entry(){Take(wrong);}}