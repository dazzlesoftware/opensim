YOption allowall;
class Gadget { public integer Read() { return 5; } }
class Other { public integer Read() { return 6; } }
Other wrong; Gadget Give(){return wrong;} default {state_entry(){}}