#!/usr/bin/env python3
"""Generate native FL Studio Patcher .fst graphs from FL-saved templates/presets.

Only documented node/port/pin/cable records are authored. Plugin D5 state is
copied byte-for-byte from each supplied native plugin preset. Unknown template
chunks and outer wrapper events are preserved. FL Studio host validation is
still required before relying on an output preset in production.
"""
from __future__ import annotations
import argparse, math, os, struct, sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from fl_studio_fst_inspector import (FstFormatError,EVENT_PLUGIN_INTERNAL_NAME,EVENT_PLUGIN_DISPLAY_NAME,
                                     EVENT_PLUGIN_STATE,iter_events,inspect_bytes)

CHUNK_HEADER=12
MAX_FST_BYTES=512*1024*1024
MAX_CHUNKS=100_000
MAX_DEPTH=24

class PatcherBuildError(ValueError): pass

@dataclass(frozen=True)
class Event:
    event_id:int
    payload:bytes

@dataclass
class Chunk:
    chunk_id:int
    payload:bytes
    children:list["Chunk"]|None=None

@dataclass(frozen=True)
class PluginPreset:
    path:Path
    name:str
    label:str
    state:bytes
    generator:bool

def _read_fst(path:Path):
    data=path.read_bytes()
    if len(data)>MAX_FST_BYTES:raise PatcherBuildError(f"{path}: file exceeds safety limit")
    report=inspect_bytes(data,MAX_FST_BYTES)
    events=[Event(i,p) for i,p in iter_events(data[22:])]
    return data,events,report

def _decode_text(payload:bytes)->str:
    for enc in ("utf-16le","utf-8","cp1252"):
        try:value=payload.decode(enc,errors="strict").rstrip("\x00").strip()
        except UnicodeDecodeError:continue
        if value and all(ord(c)>=32 or c in "\t\r\n" for c in value):return value
    raise PatcherBuildError("Cannot decode plugin name in FST metadata")

def _encode_event(event_id:int,payload:bytes)->bytes:
    prefix=(b"\xAC"+struct.pack("<I",event_id)) if event_id>0xff else bytes((event_id,))
    base=event_id>>24 if event_id>0xff else event_id
    cls=(base>>6)&3
    if cls<3:
        expected=(1,2,4)[cls]
        if len(payload)!=expected:raise PatcherBuildError(f"Event 0x{event_id:X} needs {expected} payload bytes")
        return prefix+payload
    n=len(payload);var=bytearray()
    while n>=0x80:var.append((n&0x7f)|0x80);n>>=7
    var.append(n)
    return prefix+bytes(var)+payload

def _serialize_fst(original:bytes,events:Iterable[Event])->bytes:
    body=b"".join(_encode_event(e.event_id,e.payload) for e in events)
    return original[:14]+b"FLdt"+struct.pack("<I",len(body))+body

def _read_patcher_state(events:list[Event])->tuple[int,bytes]:
    names=[_decode_text(e.payload) for e in events if e.event_id==EVENT_PLUGIN_INTERNAL_NAME]
    if not any("patcher" in n.casefold() for n in names):
        raise PatcherBuildError("Template is not a Patcher preset (missing C9 'Patcher')")
    states=[e.payload for e in events if e.event_id==EVENT_PLUGIN_STATE]
    if len(states)!=1:raise PatcherBuildError(f"Patcher template must contain exactly one D5 state; found {len(states)}")
    state=states[0]
    if len(state)<4:raise PatcherBuildError("Patcher D5 state is truncated")
    version=struct.unpack_from("<I",state)[0]
    if version not in (3,4):raise PatcherBuildError(f"Unsupported Patcher state version {version}; expected 3 or 4")
    return version,state

def _parse_chunks(data:bytes,depth:int=0,budget:list[int]|None=None)->list[Chunk]:
    if budget is None:budget=[0]
    if depth>MAX_DEPTH:raise PatcherBuildError("Patcher chunk nesting exceeds safety limit")
    out=[];off=0
    while off<len(data):
        if len(data)-off<CHUNK_HEADER:raise PatcherBuildError("Truncated Patcher chunk header")
        cid,size=struct.unpack_from("<IQ",data,off);off+=CHUNK_HEADER
        if size>len(data)-off:raise PatcherBuildError(f"Chunk {cid} exceeds its parent")
        payload=data[off:off+size];off+=size;budget[0]+=1
        if budget[0]>MAX_CHUNKS:raise PatcherBuildError("Patcher chunk count exceeds safety limit")
        children=_parse_chunks(payload,depth+1,budget) if cid==0 else None
        out.append(Chunk(cid,payload,children))
    return out

def _pack_chunk(c:Chunk)->bytes:
    payload=_serialize_chunk_payload(c)
    return struct.pack("<IQ",c.chunk_id,len(payload))+payload

def _serialize_chunk_payload(c:Chunk)->bytes:
    if c.chunk_id==0 and c.children is not None:return b"".join(_pack_chunk(x) for x in c.children)
    return c.payload

def _pack_group(children:Iterable[Chunk])->Chunk:
    return Chunk(0,b"",list(children))

def _group_children(c:Chunk)->list[Chunk]:
    if c.chunk_id!=0:return []
    if c.children is None:c.children=_parse_chunks(c.payload)
    return c.children

def _group_first_id(c:Chunk)->int|None:
    children=_group_children(c)
    return children[0].chunk_id if children else None

def _top(chunks:list[Chunk],cid:int)->Chunk|None:
    return next((c for c in chunks if c.chunk_id==cid),None)

def _text_chunk(c:Chunk,version:int)->str:
    return c.payload.decode("utf-16le" if version==4 else "cp1252",errors="replace").rstrip("\x00")

def _encode_text(s:str,version:int)->bytes:
    return s.encode("utf-16le") if version==4 else s.encode("cp1252",errors="replace")

def _plugin_preset(path:Path,mode:str,label:str|None=None)->PluginPreset:
    _,events,report=_read_fst(path)
    if report["format_code"]!=0x30:raise PatcherBuildError(f"{path}: expected plugin-state FST format 0x30")
    names=[_decode_text(e.payload) for e in events if e.event_id==EVENT_PLUGIN_INTERNAL_NAME]
    if not names:raise PatcherBuildError(f"{path}: plugin internal name event C9 missing")
    name=names[0]
    display=next((_decode_text(e.payload) for e in events if e.event_id==EVENT_PLUGIN_DISPLAY_NAME),name)
    states=[e.payload for e in events if e.event_id==EVENT_PLUGIN_STATE]
    if len(states)!=1:raise PatcherBuildError(f"{path}: expected one plugin D5 state, found {len(states)}")
    wrapper=next((e.payload for e in events if e.event_id==212),None)
    if wrapper is None or len(wrapper)<20:raise PatcherBuildError(f"{path}: wrapper settings event D4 missing/truncated")
    is_gen=bool(struct.unpack_from("<I",wrapper,16)[0]&0x10)
    if is_gen!=(mode=="generator"):
        raise PatcherBuildError(f"{path}: plugin preset type does not match --mode {mode}")
    return PluginPreset(path,name,label or display,states[0],is_gen)

def _preset_roots()->list[Path]:
    roots=[]
    for key in ("ProgramFiles","ProgramFiles(x86)"):
        base=os.environ.get(key)
        if base:
            image_line=Path(base)/"Image-Line"
            if image_line.is_dir():
                for install in image_line.glob("FL Studio*"):
                    root=install/"Data"/"Patches"/"Plugin presets"
                    if root.is_dir() and root not in roots:roots.append(root)
    profile=os.environ.get("USERPROFILE")
    if profile:
        docs=[Path(profile)/"Documents",Path(profile)/"OneDrive"/"Documents"]
        for document in docs:
            root=document/"Image-Line"/"FL Studio"/"Presets"/"Plugin presets"
            if root.is_dir() and root not in roots:roots.append(root)
    return roots

def _find_default_template(mode:str)->Path:
    category="Effects" if mode=="effect" else "Generators"
    for root in _preset_roots():
        candidate=root/category/"Patcher"/"Default.fst"
        if candidate.is_file():return candidate
    raise PatcherBuildError("Could not locate FL Studio's Default Patcher preset. Pass --template with its path.")

def _find_plugin_preset(name:str,mode:str)->Path:
    category="Effects" if mode=="effect" else "Generators"
    for root in _preset_roots():
        category_root=root/category
        if not category_root.is_dir():continue
        folders=[p for p in category_root.iterdir() if p.is_dir() and p.name.casefold()==name.casefold()]
        for folder in folders:
            candidates=sorted(folder.rglob("*.fst"),key=lambda p:(p.name.casefold()!="default.fst",len(str(p))))
            for candidate in candidates:
                try:found=_plugin_preset(candidate,mode)
                except (OSError,ValueError,FstFormatError,PatcherBuildError):continue
                if found.name.casefold()==name.casefold():return candidate
    raise PatcherBuildError(f"Could not find a {category} preset for '{name}' under the detected FL Studio preset folders. Pass --plugin with an explicit .fst path.")

def _io_pins(chunks:list[Chunk],mode:str)->tuple[int,int]:
    source_pin=destination_pin=None
    for group in chunks:
        if _group_first_id(group)!=1400:continue
        rec=next((x for x in _group_children(group) if x.chunk_id==1400),None)
        if rec is None or len(rec.payload)<21:raise PatcherBuildError("Malformed I/O pin record")
        pid=struct.unpack_from("<Q",rec.payload,0)[0]
        kind=struct.unpack_from("<I",rec.payload,8)[0]
        flags=struct.unpack_from("<I",rec.payload,12)[0]
        bus=struct.unpack_from("<i",rec.payload,17)[0]
        if bus!=0:continue
        if mode=="effect" and kind==0:
            if flags&1:source_pin=pid
            else:destination_pin=pid
        elif mode=="generator":
            if kind==1 and flags&1:source_pin=pid
            elif kind==0 and not(flags&1):destination_pin=pid
    if source_pin is None or destination_pin is None:
        need="Audio input + Audio output" if mode=="effect" else "Notes input + Audio output"
        raise PatcherBuildError(f"Template must expose {need} pins")
    return source_pin,destination_pin

def _connection(group:Chunk):
    if _group_first_id(group)!=1300:return None
    rec=next((x for x in _group_children(group) if x.chunk_id==1300),None)
    if rec is None or len(rec.payload)<25:raise PatcherBuildError("Malformed connection record")
    dest,src=struct.unpack_from("<QQ",rec.payload,0)
    flags=struct.unpack_from("<I",rec.payload,20)[0]
    kind=rec.payload[24] if flags&2 else -1
    return dest,src,kind

def _node_group(plugin:PluginPreset,version:int,node_id:int,in_id:int,out_id:int)->Chunk:
    header=bytearray(40)
    struct.pack_into("<I Q I I I",header,0,3 if plugin.generator else 2,node_id,0,1,1)
    opts=bytearray(40)
    struct.pack_into("<f i I i i i I I",opts,0,1.0,-1,0,0,0x7fffffff,60,0,0)
    input_port=struct.pack("<IIQI8s",1 if plugin.generator else 0,0,in_id,3,bytes(8))
    output_port=struct.pack("<IIQI8s",0,0,out_id,2,bytes(8))
    return _pack_group([
        Chunk(5000,bytes(header)),Chunk(5004,_encode_text(plugin.name,version)),
        Chunk(5008,_encode_text(plugin.name,version)),Chunk(5010,_encode_text(plugin.label,version)),
        Chunk(5005,plugin.state),Chunk(5007,bytes(opts)),Chunk(5009,input_port),
        Chunk(5009,output_port),Chunk(5001,b""),
    ])

def _position_group(node_id:int,x:float,y:float)->Chunk:
    return _pack_group([Chunk(1600,struct.pack("<Qff8s",node_id,x,y,bytes(8)))])

def _connection_group(dest:int,src:int,kind:int)->Chunk:
    payload=struct.pack("<QQfIB7s",dest,src,1.0,2,kind,bytes(7))
    return _pack_group([Chunk(1300,payload),Chunk(1301,b"")])

def _update_header(chunks:list[Chunk],next_id:int,node_count:int):
    header=_top(chunks,1000)
    if header is None or len(header.payload)!=64:raise PatcherBuildError("Missing 64-byte Patcher header chunk 1000")
    p=bytearray(header.payload);old=struct.unpack_from("<Q",p,0)[0]
    struct.pack_into("<Q",p,0,max(old,next_id))
    count=struct.unpack_from("<i",p,8)[0]
    struct.pack_into("<i",p,8,max(count,0)+node_count)
    header.payload=bytes(p)

def _make_state(template_state:bytes,plugins:list[PluginPreset],mode:str,gap:float)->bytes:
    if not math.isfinite(gap) or gap<80:raise PatcherBuildError("--gap must be finite and at least 80 map units")
    version=struct.unpack_from("<I",template_state,0)[0]
    chunks=_parse_chunks(template_state[4:])
    ends=[c for c in chunks if c.chunk_id==1001]
    if len(ends)!=1 or ends[0].payload:raise PatcherBuildError("Template must have exactly one empty 1001 end marker")
    source_pin,dest_pin=_io_pins(chunks,mode)
    # Preserve the stock empty Control Surface node, but reject non-default graph nodes.
    for group in chunks:
        if _group_first_id(group)!=5000:continue
        namec=next((c for c in _group_children(group) if c.chunk_id==5008),None)
        name=_text_chunk(namec,version).casefold() if namec else ""
        if name not in ("control surface","surface"):
            raise PatcherBuildError("Only a clean Default Patcher template (optionally with empty Control Surface) is supported")
    links=[c for c in chunks if _group_first_id(c)==1300]
    direct=False
    for group in links:
        dest,src,kind=_connection(group)
        if mode=="effect" and src==source_pin and dest==dest_pin and kind in (-1,0):direct=True
        else:raise PatcherBuildError("Template has non-default cables; use a clean FL-saved Default Patcher preset")
    if mode=="effect" and not direct:
        raise PatcherBuildError("Effect template must contain its default Audio input -> Audio output bypass cable")
    header=_top(chunks,1000)
    if header is None or len(header.payload)!=64:raise PatcherBuildError("Missing Patcher header chunk 1000")
    next_id=struct.unpack_from("<Q",header.payload,0)[0]
    if next_id<1:raise PatcherBuildError("Invalid next-free Patcher ID")
    # Guard against a stale next-free counter colliding with any existing node/port/pin IDs.
    max_id=0
    for group in chunks:
        first=_group_first_id(group)
        if first==1400:
            rec=next(c for c in _group_children(group) if c.chunk_id==1400)
            if len(rec.payload)>=8:max_id=max(max_id,struct.unpack_from("<Q",rec.payload)[0])
        elif first==5000:
            children=_group_children(group);rec=children[0]
            if len(rec.payload)>=12:max_id=max(max_id,struct.unpack_from("<Q",rec.payload,4)[0])
            for port in (c for c in children if c.chunk_id==5009):
                if len(port.payload)>=16:max_id=max(max_id,struct.unpack_from("<Q",port.payload,8)[0])
    next_id=max(next_id,max_id+1)
    nodes=[];positions=[];connections=[];allocated=[]
    for i,plugin in enumerate(plugins):
        nid,ip,op=next_id,next_id+1,next_id+2;next_id+=3
        allocated.append((nid,ip,op))
        nodes.append(_node_group(plugin,version,nid,ip,op))
        positions.append(_position_group(nid,260.0+i*gap,180.0))
    links=[]
    if mode=="effect":
        previous=source_pin
        for nid,ip,op in allocated:
            links.append((ip,previous,0));previous=op
        links.append((dest_pin,previous,0))
    else:
        for nid,ip,op in allocated:
            links.append((ip,source_pin,1));links.append((dest_pin,op,0))
    connections=[_connection_group(d,s,k) for d,s,k in links]
    _update_header(chunks,next_id,len(plugins))
    chunks=[c for c in chunks if not(c.chunk_id==0 and _group_first_id(c)==1300)]
    end_index=next(i for i,c in enumerate(chunks) if c.chunk_id==1001)
    chunks[end_index:end_index]=nodes+connections+positions
    return struct.pack("<I",version)+b"".join(_pack_chunk(c) for c in chunks)

def generate(template_path:Path,plugin_paths:list[Path],output_path:Path,mode:str="effect",labels:list[str]|None=None,gap:float=220.0)->dict:
    if mode not in ("effect","generator"):raise PatcherBuildError("mode must be effect or generator")
    if not plugin_paths:raise PatcherBuildError("At least one --plugin preset is required")
    _,template_events,template_report=_read_fst(template_path)
    if template_report["format_code"]!=0x30:raise PatcherBuildError("Template must be plugin-state FST format 0x30")
    version,template_state=_read_patcher_state(template_events)
    labels=labels or []
    if labels and len(labels)!=len(plugin_paths):raise PatcherBuildError("Provide zero labels or one --label per --plugin")
    plugins=[_plugin_preset(p,mode,labels[i] if labels else None) for i,p in enumerate(plugin_paths)]
    state=_make_state(template_state,plugins,mode,gap)
    replaced=False;out_events=[]
    for e in template_events:
        if e.event_id==EVENT_PLUGIN_STATE:
            if replaced:raise PatcherBuildError("Multiple template D5 states; refusing ambiguous replacement")
            out_events.append(Event(e.event_id,state));replaced=True
        else:out_events.append(e)
    if not replaced:raise PatcherBuildError("Template has no D5 state")
    output=_serialize_fst(template_path.read_bytes(),out_events)
    output_path.parent.mkdir(parents=True,exist_ok=True);output_path.write_bytes(output)
    return {"output":str(output_path),"mode":mode,"plugins":[{"name":p.name,"label":p.label,"state_bytes":len(p.state)} for p in plugins],
            "state_version":version,"output_bytes":len(output),"host_round_trip_verified":False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--template",type=Path,help="FL-saved clean Patcher Default.fst (auto-detected when omitted)")
    p.add_argument("--plugin",action="append",type=Path,help="FL-saved native plugin .fst; repeat for chain")
    p.add_argument("--plugin-name",action="append",help="Find a factory preset by plugin folder/name; repeat for chain")
    p.add_argument("--standard-rack",action="store_true",help="Auto-build EQ + Limiter (effect) or Sytrus (generator) from factory presets")
    p.add_argument("--label",action="append",help="Optional node label, one per plugin")
    p.add_argument("--mode",choices=("effect","generator"),default="effect")
    p.add_argument("--gap",type=float,default=220.0);p.add_argument("--output",required=True,type=Path)
    a=p.parse_args()
    try:
        if a.plugin and a.plugin_name:raise PatcherBuildError("Use --plugin paths or --plugin-name lookup, not both")
        if a.standard_rack and (a.plugin or a.plugin_name):raise PatcherBuildError("--standard-rack cannot be combined with --plugin or --plugin-name")
        template=a.template or _find_default_template(a.mode)
        if a.standard_rack:
            names=["Fruity Parametric EQ 2","Fruity Limiter"] if a.mode=="effect" else ["Sytrus"]
            plugin_paths=[_find_plugin_preset(name,a.mode) for name in names]
        elif a.plugin_name:
            plugin_paths=[_find_plugin_preset(name,a.mode) for name in a.plugin_name]
        elif a.plugin:
            plugin_paths=a.plugin
        else:
            raise PatcherBuildError("Supply --plugin, --plugin-name, or --standard-rack")
        r=generate(template,plugin_paths,a.output,a.mode,a.label,a.gap)
        print(f"Generated native Patcher preset: {r['output']}")
        print(f"Mode: {r['mode']}; nodes: {len(r['plugins'])}; bytes: {r['output_bytes']}")
        print("FL Studio host round-trip: NOT YET VERIFIED")
        return 0
    except (OSError,ValueError,FstFormatError,PatcherBuildError,struct.error) as e:
        print(f"native Patcher generation failed: {e}",file=sys.stderr);return 2
if __name__=="__main__":raise SystemExit(main())
