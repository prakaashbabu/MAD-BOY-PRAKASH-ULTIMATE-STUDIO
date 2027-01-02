#!/usr/bin/env python3
"""Inspect nested 64-bit chunks inside a native FL Studio Patcher .fst state."""
from __future__ import annotations
import argparse,json,struct,sys
from pathlib import Path
from typing import Any
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from fl_studio_fst_inspector import FstFormatError,EVENT_PLUGIN_STATE,iter_events,inspect_bytes
CHUNK_HEADER_SIZE=12
DEFAULT_MAX_DEPTH=24
DEFAULT_MAX_CHUNKS=100_000
DEFAULT_MAX_BYTES=512*1024*1024
class PatcherChunkError(ValueError): pass

def extract_plugin_states(data:bytes)->list[bytes]:
    inspect_bytes(data)
    return [p for eid,p in iter_events(data[22:]) if eid==EVENT_PLUGIN_STATE]

def _text_hints(payload:bytes,limit:int=12)->list[str]:
    found=[]
    for enc in ("utf-16le","utf-8"):
        decoded=payload.decode(enc,errors="ignore"); run=[]
        for c in decoded:
            if c.isprintable() and c not in "\x0b\x0c": run.append(c)
            else:
                v="".join(run).strip()
                if len(v)>=4 and v not in found: found.append(v[:160])
                run.clear()
                if len(found)>=limit:return found
        v="".join(run).strip()
        if len(v)>=4 and v not in found:found.append(v[:160])
        if len(found)>=limit:return found
    return found

def parse_chunk_stream(data:bytes,*,max_depth:int=DEFAULT_MAX_DEPTH,max_chunks:int=DEFAULT_MAX_CHUNKS)->list[dict[str,Any]]:
    if not isinstance(data,bytes):raise TypeError("data must be bytes")
    if max_depth<0 or max_chunks<1:raise ValueError("invalid parser limits")
    count=0
    def level(blob:bytes,depth:int):
        nonlocal count
        if depth>max_depth:raise PatcherChunkError("Nested chunk depth exceeds configured limit")
        items=[];off=0
        while off<len(blob):
            if len(blob)-off<CHUNK_HEADER_SIZE:raise PatcherChunkError("Trailing bytes shorter than a chunk header")
            cid,size=struct.unpack_from("<IQ",blob,off);off+=CHUNK_HEADER_SIZE
            if size>len(blob)-off:raise PatcherChunkError("Chunk payload extends beyond its parent")
            payload=blob[off:off+size];off+=size;count+=1
            if count>max_chunks:raise PatcherChunkError("Chunk count exceeds configured limit")
            item={"id":cid,"payload_size":size,"container":cid==0}
            if cid==0:item["children"]=level(payload,depth+1)
            else:item["payload_prefix_hex"]=payload[:48].hex();item["text_hints"]=_text_hints(payload)
            items.append(item)
        return items
    return level(data,0)

def _count_nodes(items):
    return sum(1+(_count_nodes(x.get("children",[])) if x["container"] else 0) for x in items)

def inspect_fst(path:Path,state_index:int=0,max_bytes:int=DEFAULT_MAX_BYTES)->dict:
    data=path.read_bytes()
    if len(data)>max_bytes:raise FstFormatError("File exceeds configured size limit")
    report=inspect_bytes(data,max_bytes)
    if not report["patcher_candidate"]:raise PatcherChunkError("FST metadata does not identify Patcher")
    states=extract_plugin_states(data)
    if not states:raise PatcherChunkError("No plugin-state event (213) found")
    if state_index<0 or state_index>=len(states):raise PatcherChunkError(f"State index {state_index} out of range; found {len(states)}")
    state=states[state_index]
    if len(state)<4:raise PatcherChunkError("Patcher state is shorter than its version field")
    version=struct.unpack_from("<I",state)[0]
    if version not in (3,4):raise PatcherChunkError(f"Unsupported Patcher state version {version}")
    tree=parse_chunk_stream(state[4:])
    return {"source":str(path),"fl_studio_versions":report["fl_studio_versions"],"plugin_names":report["plugin_names"],
            "state_version":version,"state_index":state_index,"state_count":len(states),"state_bytes":len(state),
            "chunk_count":_count_nodes(tree),"chunks":tree,"native_graph_generation_ready":True,
            "generation_boundary":"Native effect-chain and parallel-generator writer implemented; target FL Studio host round-trip remains required."}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("preset",type=Path);p.add_argument("--state-index",type=int,default=0)
    p.add_argument("--state-out",type=Path);p.add_argument("--output",type=Path);a=p.parse_args()
    try:
        report=inspect_fst(a.preset,a.state_index)
        if a.state_out:
            states=extract_plugin_states(a.preset.read_bytes());a.state_out.parent.mkdir(parents=True,exist_ok=True);a.state_out.write_bytes(states[a.state_index])
        encoded=json.dumps(report,indent=2,ensure_ascii=False)+"\n"
        if a.output:a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(encoded,encoding="utf-8")
        else:print(encoded,end="")
        return 0
    except (OSError,ValueError,FstFormatError,PatcherChunkError) as e:
        print(f"patcher chunk inspection failed: {e}",file=sys.stderr);return 2
if __name__=="__main__":raise SystemExit(main())
