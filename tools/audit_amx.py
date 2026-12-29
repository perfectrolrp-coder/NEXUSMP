#!/usr/bin/env python3
"""Static import audit: lists known names; does not load AMX or guarantee semantics."""
import argparse,json,re,struct
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
MAX=16*1024*1024
HEADER=struct.Struct("<iHBBhh11i")
def table_names(file,table):
    text=file.read_text(encoding="utf-8",errors="replace")
    start=text.index(table);end=text.index("};",start)
    return set(re.findall(r'\{\s*"([^"]+)"\s*,',text[start:end]))
def supported():
    runtime=table_names(ROOT/"src/scripting/pawn_runtime.cpp","static const AMX_NATIVE_INFO table[]")
    core=table_names(ROOT/"third_party/pawn/source/amx/amxcore.c","core_Natives[]")-{"getproperty","setproperty","deleteproperty","existproperty"}
    floats=table_names(ROOT/"third_party/pawn/source/amx/amxfloat.c","float_Natives[]")
    return runtime|core|floats
def imports(path):
    size=path.stat().st_size
    if not HEADER.size<=size<=MAX:raise ValueError("Unsupported file size")
    raw=path.read_bytes()
    h=HEADER.unpack_from(raw)
    declared,magic,fv,vm,flags,entry,cod,dat,hea,stp,cip,publics,natives,libraries,pubvars,tags,nametable=h
    if magic!=0xF1E0 or entry!=8 or not HEADER.size<=publics<=natives<=libraries<=pubvars<=tags<=nametable<=cod-2<=declared-2<size:
        raise ValueError("Unsupported or invalid 32-bit AMX table layout")
    if (libraries-natives)%entry:raise ValueError("Invalid native table length")
    names=set()
    for off in range(natives,libraries,entry):
        address,nameoff=struct.unpack_from("<II",raw,off)
        if address or not nametable+2<=nameoff<cod:raise ValueError("Invalid native definition")
        end=raw.find(b"\0",nameoff,min(cod,nameoff+64))
        if end<=nameoff:raise ValueError("Invalid native name")
        names.add(raw[nameoff:end].decode("ascii"))
    return names,fv,vm
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("amx",type=Path);p.add_argument("--json",action="store_true");args=p.parse_args()
    try: names,fv,vm=imports(args.amx)
    except (OSError,ValueError,struct.error) as e:p.exit(2,f"Cannot audit AMX: {e}\n")
    known=supported();missing=sorted(names-known)
    result={"file":str(args.amx),"bytecode":f"{fv}/{vm}","version_supported":(fv,vm) in ((8,8),(9,10)),"known_by_name":sorted(names&known),"missing":missing,"warning":"Name-only audit. Signatures, callbacks, dependencies and gameplay need separate validation."}
    if args.json:print(json.dumps(result,indent=2))
    else:
        print(f"AMX {result['bytecode']} | known imports {len(names&known)}/{len(names)}")
        print("Supported bytecode version:",result["version_supported"])
        for name in missing:print("MISSING",name)
        print(result["warning"])
    return int(bool(missing) or not result["version_supported"])
if __name__=="__main__":raise SystemExit(main())
