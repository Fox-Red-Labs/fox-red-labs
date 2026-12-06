# Lean: es.next without BigInt, Proxy, Reflect and modules. Realms, WeakRef, typed arrays and Map/Set stay on: upstream does not build with them off at this commit (see PORTING-NOTES.md).
JERRY_BUILTIN_BIGINT=0
JERRY_BUILTIN_PROXY=0
JERRY_BUILTIN_REFLECT=0
JERRY_MODULE_SYSTEM=0
