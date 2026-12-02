YOption allowall;
class Gadget { public integer Read() { return 5; } }
class Other { public integer Read() { return 6; } }
class Holder {public Gadget value;} Holder holder; Other wrong; default {state_entry(){holder = new Holder(); holder.value = wrong;}}