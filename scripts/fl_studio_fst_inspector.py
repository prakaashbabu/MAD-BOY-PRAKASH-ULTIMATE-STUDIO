#!/usr/bin/env python3
"""Read-only structural inspector for FL Studio .fst containers."""
from __future__ import annotations
import argparse, json, struct
from collections import Counter
from pathlib import Path

HEADER_SIZE = 18
DEFAULT_MAX_BYTES = 512 * 1024 * 1024
MAX_EMBEDDED_STRINGS = 128
MAX_EMBEDDED_STRING_CHARS = 160
KNOWN_FORMATS = {0x20:"channel_state",0x30:"plugin_state",0x31:"generator_state",0x32:"effect_state",0x40:"insert_state"}
EVENT_VERSION, EVENT_PLUGIN_INTERNAL_NAME, EVENT_PLUGIN_DISPLAY_NAME, EVENT_PLUGIN_STATE = 199, 201, 203, 213

class FstFormatError(ValueError):
    """Malformed or unsafe FL Studio FST container."""

def _read_varint(data: bytes, offset: int) -> tuple[int,int]:
    value=0
    for index in range(5):
        pos=offset+index
        if pos>=len(data): raise FstFormatError("Truncated variable-length event size")
        byte=data[pos]; value |= (byte&0x7f) << (7*index)
        if not byte&0x80:
            if value>0xffffffff: raise FstFormatError("Variable-length event size exceeds 32-bit limit")
            return value,index+1
    raise FstFormatError("Variable-length event size uses more than five bytes")

def _event_size_class(event_id:int)->int:
    base=event_id>>24 if event_id>0xff else event_id
    return (base>>6)&3

def iter_events(event_data:bytes):
    """Yield (event_id, payload), including FL's 0xAC extended-ID escape."""
    offset=0
    while offset<len(event_data):
        event_id=event_data[offset]; offset+=1
        if event_id==0xac:
            if offset+4>len(event_data): raise FstFormatError("Truncated extended event ID")
            event_id=struct.unpack_from("<I",event_data,offset)[0]; offset+=4
        cls=_event_size_class(event_id)
        if cls==0: size=1
        elif cls==1: size=2
        elif cls==2: size=4
        else:
            size,prefix=_read_varint(event_data,offset); offset+=prefix
        end=offset+size
        if end>len(event_data): raise FstFormatError("Event payload extends beyond FLdt data")
        yield event_id,event_data[offset:end]
        offset=end

def _decode_text(payload:bytes,encoding:str):
    try: value=payload.decode(encoding,errors="strict").rstrip("\x00").strip()
    except UnicodeDecodeError: return None
    if not value or any(ord(c)<32 and c not in "\t\r\n" for c in value): return None
    return value[:256]

def _extract_utf16le_hints(payload:bytes):
    found=[]; seen=set(); current=[]
    def finish():
        value="".join(current).strip(); current.clear()
        if len(value)>=4 and value not in seen and len(found)<MAX_EMBEDDED_STRINGS:
            seen.add(value); found.append(value[:MAX_EMBEDDED_STRING_CHARS])
    for offset in range(0,len(payload)-1,2):
        cp=payload[offset]|(payload[offset+1]<<8)
        if 32<=cp<=126 or cp in (9,10,13):
            current.append(chr(cp))
            if len(current)>MAX_EMBEDDED_STRING_CHARS: finish()
        else:
            finish()
            if len(found)>=MAX_EMBEDDED_STRINGS: break
    finish()
    return found

def inspect_bytes(data:bytes,max_bytes:int=DEFAULT_MAX_BYTES)->dict:
    if not isinstance(data,bytes): raise TypeError("data must be bytes")
    if max_bytes<=0: raise ValueError("max_bytes must be positive")
    if len(data)>max_bytes: raise FstFormatError("File exceeds configured size limit")
    if len(data)<22: raise FstFormatError("File is shorter than the FLhd/FLdt headers")
    magic,hdr,fmt,channels,ppq=struct.unpack("<4sIhHH",data[:14])
    if magic!=b"FLhd": raise FstFormatError("Missing FLhd header")
    if hdr!=6: raise FstFormatError("Unexpected FLhd header payload size")
    if fmt not in KNOWN_FORMATS: raise FstFormatError("Unsupported or unknown FST file format: "+str(fmt))
    if data[14:18]!=b"FLdt": raise FstFormatError("Missing FLdt data chunk")
    declared=struct.unpack_from("<I",data,18)[0]; event_data=data[22:]
    if declared!=len(event_data): raise FstFormatError("FLdt declared size does not match remaining file bytes")
    counts=Counter(); versions=[]; names=[]; hints=[]; state_bytes=0; state_events=0
    for eid,payload in iter_events(event_data):
        counts[eid]+=1
        if eid==EVENT_VERSION:
            t=_decode_text(payload,"utf-8")
            if t: versions.append(t)
        elif eid in (EVENT_PLUGIN_INTERNAL_NAME,EVENT_PLUGIN_DISPLAY_NAME):
            t=_decode_text(payload,"utf-16le") or _decode_text(payload,"utf-8")
            if t and t not in names: names.append(t)
        elif eid==EVENT_PLUGIN_STATE:
            state_events+=1; state_bytes+=len(payload)
            for t in _extract_utf16le_hints(payload):
                if t not in hints: hints.append(t)
                if len(hints)>=MAX_EMBEDDED_STRINGS: break
    candidate=any("patcher" in n.casefold() for n in names)
    return {"valid_container":True,"format_code":fmt,"format_name":KNOWN_FORMATS[fmt],"channel_count":channels,
            "ppq":ppq,"file_size_bytes":len(data),"event_stream_bytes":len(event_data),"event_count":sum(counts.values()),
            "event_counts":{str(k):counts[k] for k in sorted(counts)},"fl_studio_versions":versions,"plugin_names":names,
            "patcher_candidate":candidate,"opaque_plugin_state_events":state_events,"opaque_plugin_state_bytes":state_bytes,
            "embedded_state_text_hints":hints,"embedded_state_text_is_graph_data":False,"patcher_graph_decoded":False,
            "graph_status":"Patcher identity recognized; state text hints are not graph records." if candidate else "No Patcher identity recognized.",
            "safety":"Read-only inspection; input bytes are never modified."}

def inspect_file(path:Path,max_bytes:int=DEFAULT_MAX_BYTES)->dict:
    if not path.is_file(): raise FstFormatError("Input path is not a regular file")
    if path.stat().st_size>max_bytes: raise FstFormatError("File exceeds configured size limit")
    return inspect_bytes(path.read_bytes(),max_bytes)

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument("preset",type=Path); p.add_argument("--max-bytes",type=int,default=DEFAULT_MAX_BYTES)
    a=p.parse_args()
    try: print(json.dumps(inspect_file(a.preset,a.max_bytes),indent=2,ensure_ascii=False)); return 0
    except (OSError,FstFormatError,ValueError) as e: p.error(str(e))
if __name__=="__main__": raise SystemExit(main())
