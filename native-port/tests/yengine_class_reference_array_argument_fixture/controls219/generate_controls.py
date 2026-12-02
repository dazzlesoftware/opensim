"""Freeze real portable-wire controls for the four genuine187 producers."""
import copy
import hashlib
import json
from pathlib import Path
import struct

from portable_record_support import Reader, encode, text

ROOT = Path(__file__).resolve().parent
REFERENCE = ROOT.parent / "script-class-array-mixed-arguments-phase211-reference"


def declaration(value):
    result = bytes([5]) + text(value["name"]) + text(value["return_type"])
    result += struct.pack("<i", len(value["arguments"]))
    for name, kind in value["arguments"]:
        result += text(name) + text(kind)
    return result


def main():
    output = ROOT / "wire-v3"
    assert not output.exists(), "Refusing to overwrite control evidence"
    output.mkdir()
    rows = []
    names = ["mixed_local_global", "global_holder_field",
             "three_distinct_globals", "forwarded_parameter"]
    for platform in ["windows", "linux"]:
        for name in names:
            original = (REFERENCE / platform / name / "original.yobj").read_bytes()
            reader = Reader(original)
            methods = reader.methods()
            method_name = "Forward(Item[])" if name == "forwarded_parameter" else "default state_entry"
            method = methods[method_name]
            records = method["records"]
            calls = [i for i, value in enumerate(records) if value["kind"] == 13
                     and value["strings"][0].startswith("Leaf(" if name == "forwarded_parameter" else "Echo(")]
            assert len(calls) == 1
            call = calls[0]
            callee = records[call]["strings"][0]
            count = 1 if name == "forwarded_parameter" else 3 if name == "three_distinct_globals" else 2
            operation_indices = [i for i in range(call) if "opcode" in records[i]]
            loads = operation_indices[-count:]
            instance = operation_indices[-count - 1]
            declarations = [r["integers"][0] for r in records if r["kind"] == 4]
            logical_map = {number: 1000 + i * 7 for i, number in enumerate(declarations)}
            stores = []
            producers = []
            for position, load in enumerate(loads):
                local = records[load]["integers"][0]
                definitions = [i for i in range(call) if records[i]["kind"] == 9
                               and records[i].get("opcode") in (0x13, 0xFE0E)
                               and records[i]["integers"] == [local]]
                assert len(definitions) == 1
                store = definitions[0]
                stores.append(store)
                preceding = [i for i in range(store) if "opcode" in records[i]]
                length = 1 if name == "forwarded_parameter" or (name == "mixed_local_global" and position == 0) else 9 if name == "global_holder_field" and position == 1 else 5
                producers.append(preceding[-length:])

            def update(changed, index, **fields):
                changed[index].update(fields)
                changed[index]["raw"] = encode(changed[index])

            def emit(label, accepted, mutate=lambda records: None, mutate_declaration=None):
                changed = copy.deepcopy(records)
                mutate(changed)
                replacements = [(method["start"], method["end"], b"".join(r["raw"] for r in changed))]
                if mutate_declaration:
                    header = copy.deepcopy(reader.declarations[callee])
                    mutate_declaration(header)
                    replacements.append((header["start"], header["end"], declaration(header)))
                payload = original
                for begin, end, data in sorted(replacements, reverse=True):
                    payload = payload[:begin] + data + payload[end:]
                parsed = Reader(payload)
                decoded = parsed.methods()[method_name]["records"]
                actual_call = call
                assert decoded[actual_call]["kind"] == 13
                assert decoded[actual_call]["strings"] == changed[call]["strings"]
                actual_operations = [i for i in range(actual_call) if "opcode" in decoded[i]]
                actual_loads = actual_operations[-count:]
                path = output / platform / name / (label + ".yobj")
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(payload)
                rows.append({"platform": platform, "name": name, "method": method_name, "label": label, "accepted": accepted,
                             "path": path.relative_to(ROOT).as_posix(),
                             "sha256": hashlib.sha256(payload).hexdigest(),
                             "loads": [{"record": i, "kind": decoded[i]["kind"],
                                        "opcode": decoded[i]["opcode"], "integers": decoded[i]["integers"],
                                        "strings": decoded[i]["strings"]} for i in actual_loads]})

            def numeric(changed, renamed=False, wrong=False, source_local=False):
                if renamed:
                    for i, value in enumerate(changed):
                        if value["kind"] in (4, 9):
                            update(changed, i, integers=[logical_map[value["integers"][0]]])
                targets = [producers[0][0]] if source_local else loads
                for target in targets:
                    logical = records[target]["integers"][0]
                    number = logical_map[logical] if wrong else declarations.index(logical)
                    update(changed, target, kind=17, opcode=0xFE0C, integers=[number], strings=[])

            emit("canonical_original", True)
            emit("numeric_physical_argument_loads", True, numeric)
            emit("renumbered_logical_numeric_physical", True, lambda changed: numeric(changed, renamed=True))
            emit("short_builder_argument_loads", True,
                 lambda changed: [update(changed, i, opcode=0x11) for i in loads])
            emit("numeric_logical_id_not_physical", False,
                 lambda changed: numeric(changed, renamed=True, wrong=True))
            emit("wrong_known_callee", False,
                 lambda changed: update(changed, call, strings=["Item.$new()"] ))
            emit("wrong_instance_role", False,
                 lambda changed: update(changed, instance, integers=[declarations[1]]))
            emit("actual_call_coordinate", False,
                 lambda changed: update(changed, call, column=changed[call]["column"] + 1))
            emit("callee_return_abi", False, mutate_declaration=lambda d: d.update(return_type="string"))

            def argument_abi(header):
                arguments = list(header["arguments"])
                arguments[-1] = ("object", arguments[-1][1])
                header["arguments"] = arguments

            emit("callee_parameter_abi", False, mutate_declaration=argument_abi)
            for position, (load, store, producer) in enumerate(zip(loads, stores, producers)):
                prefix = "arg" + str(position) + "_"
                emit(prefix + "string_load_overload", False,
                     lambda changed, i=load: update(changed, i, kind=18, opcode=0xFE0C, integers=[], strings=["junk"]))
                emit(prefix + "instance_as_temp", False,
                     lambda changed, i=load: update(changed, i, integers=[declarations[0]]))
                emit(prefix + "load_coordinate", False,
                     lambda changed, i=load: update(changed, i, column=changed[i]["column"] + 1))
                emit(prefix + "store_coordinate", False,
                     lambda changed, i=store: update(changed, i, column=changed[i]["column"] + 1))
                emit(prefix + "string_store_overload", False,
                     lambda changed, i=store: update(changed, i, kind=18, opcode=0xFE0E, integers=[], strings=["junk"]))
                emit(prefix + "producer_leaf_coordinate", False,
                     lambda changed, i=producer[-1]: update(changed, i, column=changed[i]["column"] + 1))
                emit(prefix + "producer_first_coordinate", False,
                     lambda changed, i=producer[0]: update(changed, i, column=changed[i]["column"] + 1))
            if name == "mixed_local_global":
                source_load = producers[0][0]
                source_id = records[source_load]["integers"][0]
                source_declaration = next(i for i, value in enumerate(records)
                                          if value["kind"] == 4 and value["integers"] == [source_id])
                emit("source_local_numeric_physical", True, lambda changed: numeric(changed, source_local=True))
                emit("source_local_renumbered_numeric_physical", True,
                     lambda changed: numeric(changed, renamed=True, source_local=True))
                emit("source_local_wrong_role", False,
                     lambda changed: update(changed, source_load, integers=[declarations[1]]))
                emit("source_local_string_overload", False,
                     lambda changed: update(changed, source_load, kind=18, opcode=0xFE0C, integers=[], strings=["junk"]))
                emit("source_local_declaration_name", False,
                     lambda changed: update(changed, source_declaration, strings=["renamed", "sdtclobj"]))
                emit("source_local_declaration_type", False,
                     lambda changed: update(changed, source_declaration, strings=["local", "object"]))
                emit("source_local_numeric_logical_not_physical", False,
                     lambda changed: numeric(changed, renamed=True, wrong=True, source_local=True))
            if name == "global_holder_field":
                producer = producers[1]
                emit("holder_global_bank", False,
                     lambda changed: update(changed, producer[3], integers=[1]))
                emit("holder_field_lane", False,
                     lambda changed: update(changed, producer[6], strings=[changed[producer[6]]["strings"][0], "iarObjects"]))
                emit("holder_field_index", False,
                     lambda changed: update(changed, producer[7], integers=[1]))
                emit("holder_owner_type", False,
                     lambda changed: update(changed, producer[5], strings=["object", "instVars"]))
                emit("holder_field_element_type", False,
                     lambda changed: update(changed, producer[8], strings=["object"]))
            if name == "forwarded_parameter":
                source_load = producers[0][0]
                emit("forward_parameter_numeric_argument", True,
                     lambda changed: update(changed, source_load, kind=17, opcode=0xFE09, integers=[1], strings=[]))
                emit("forward_parameter_instance_argument", False,
                     lambda changed: update(changed, source_load, kind=7, opcode=0x02, integers=[], strings=[]))
                emit("forward_parameter_out_of_range", False,
                     lambda changed: update(changed, source_load, kind=17, opcode=0xFE09, integers=[2], strings=[]))
                emit("forward_parameter_string_overload", False,
                     lambda changed: update(changed, source_load, kind=18, opcode=0xFE09, integers=[], strings=["junk"]))
            if count == 3:
                emit("third_argument_duplicate_first", False,
                     lambda changed: update(changed, loads[2], integers=changed[loads[0]]["integers"]))
                emit("third_argument_wrong_bank", False,
                     lambda changed: update(changed, producers[2][3], integers=[0]))
            if count >= 2:
                emit("duplicate_argument_temporary", False,
                     lambda changed: update(changed, loads[1], integers=changed[loads[0]]["integers"]))

                def swapped(changed):
                    first, second = changed[loads[0]]["integers"], changed[loads[1]]["integers"]
                    update(changed, loads[0], integers=second)
                    update(changed, loads[1], integers=first)

                emit("swapped_argument_temporary_order", False, swapped)
                emit("wrong_second_source_bank", False,
                     lambda changed: update(changed, producers[1][3], integers=[0]))
    inventory = {"originalGroups": 8, "positive": sum(row["accepted"] for row in rows),
                 "negative": sum(not row["accepted"] for row in rows), "cases": rows}
    (ROOT / "inventory.json").write_bytes((json.dumps(inventory, indent=2) + "\n").encode("ascii"))
    print(json.dumps({key: inventory[key] for key in ["originalGroups", "positive", "negative"]}, indent=2))


if __name__ == "__main__":
    main()
