YOption allowall;
class Gadget { public integer Read() { return 5; } }
class Other { public integer Read() { return 6; } }
Gadget target; Other wrong; default {state_entry(){target = wrong;}}