# ORIGINAL interface parameter restore timing

Unchanged original .NET8.0.34 both OS:4 real captures+4 independent fresh imports. Exact source/assembly/wire/type hashes pinned. No native builds or parity claim.

Original MigrateIn/after_load retains captured parameter table and local table aliases with global alias. Generated parameter CastObj2IFace executes only ResumeEx, before jumping to suspended call label. Direct parameter return proves live returned==alias while migrated/fresh returned!=alias, returned binds regenerated class cache. Companion source saves p into local old before Sleep, then writes both after Sleep: migrated paramOut==returned(newcache), localOut==alias(oldtable), paramOut!=localOut. Live all four share original cache.

Portable method/slot ABI is delarr[] (original internal type alias for Delegate[]), wire array element de. Parameter prologue ldelem.ref; ldstr Reader; call CastObj2IFace(Object,String); starg1. Local prologue uses direct castclass delarr[]. Original after_load capture slots are still unchanged; native pending parameter conversion must defer until actual resumed frame entry. Internal checkpoint of a live suspended frame must not introduce original reconstruction behavior; persistent/original restoration reconstructs cache and schedules only helper-marked parameter conversions.

Global/total heap20(simple) or36(param+local), locals0, unchanged at all stages. Cached alias observer independently identifies the returned/paramOut table as regenerated cache. Verification contains all four raw captured parameter/local aliases, full tag offsets, original YOBJ header and exact frame names.
