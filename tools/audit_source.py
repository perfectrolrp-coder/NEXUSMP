#!/usr/bin/env python3
"""Read-only, heuristic migration audit of a Pawn source (or member of ZIP).
Counts syntactic calls, not compiled imports. No private source is copied.
"""
import argparse,collections,json,re,zipfile
from pathlib import Path
from audit_amx import supported
MAX=20*1024*1024
PLUGIN={
    "MySQL":re.compile(r"^(mysql_|cache_)"),
    "sscanf":re.compile(r"^sscanf(?:_|$)"),
    "Streamer":re.compile(r"^(?:Streamer_|(?:Create|Destroy|Set|Get|Update|IsValid|IsPlayerIn|Toggle).*Dynamic)"),
    "FCNPC":re.compile(r"^FCNPC_"),
    "ColAndreas":re.compile(r"^CA_"),
    "YSF":re.compile(r"^YSF_"),
}
CANDIDATES=re.compile(r"^(?:[GS]etPlayer|IsPlayer|[GS]etVehicle|[GS]etObject|Create|Destroy|(?:Player)?TextDraw|ShowPlayer|SendClient|SetTimer|KillTimer|AddStaticVehicle|GivePlayer|ResetPlayer|TogglePlayer|RemovePlayer|RemoveBuilding|AttachObject|GameText|SelectTextDraw|CancelSelectTextDraw|str(?:len|cmp|cat|find|mid|val|ins|del)|valstr|format|printf|print|gettime|getdate|GetTickCount)")
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("source",type=Path);p.add_argument("--member");p.add_argument("--json",action="store_true");args=p.parse_args()
    if args.member:
        with zipfile.ZipFile(args.source) as z:
            info=z.getinfo(args.member)
            if info.file_size>MAX:p.error("source too large")
            data=z.read(info)
    else:
        if args.source.stat().st_size>MAX:p.error("source too large")
        data=args.source.read_bytes()
    text=data.decode("latin1")
    includes=re.findall(r"^\s*#include\s+([<\"][^>\"\r\n]+[>\"])",text,re.M)
    stripped=re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*'," ",text,flags=re.S)
    counts=collections.Counter(re.findall(r"\b([A-Za-z_]\w*)\s*\(",stripped))
    known=supported()
    recognized={k:v for k,v in counts.most_common() if k in known}
    plugin={kind:{k:v for k,v in counts.most_common() if patt.match(k) and k not in known} for kind,patt in PLUGIN.items()}
    missing={k:v for k,v in counts.most_common() if CANDIDATES.match(k) and k not in known and not any(k in d for d in plugin.values())}
    result={"includes":includes,"recognized_symbols":len(recognized),"recognized_calls":sum(recognized.values()),"recognized":recognized,"possible_plugin_calls":plugin,"unmapped_candidate_symbols":len(missing),"unmapped_candidates":missing,"warning":"Heuristic source references only, may include declarations/macros/custom functions. Not proof of AMX or client compatibility."}
    if args.json:print(json.dumps(result,indent=2))
    else:
        print("Includes:",", ".join(includes))
        print("Recognized symbols:",len(recognized),"references:",sum(recognized.values()))
        for name,group in plugin.items():print(name,len(group),"possible symbols",sum(group.values()),"references")
        print("Unmapped candidate symbols:",len(missing))
        print("Highest-frequency:",", ".join(f"{k} ({v})" for k,v in list(missing.items())[:15]))
        print(result["warning"])
if __name__=="__main__":main()
