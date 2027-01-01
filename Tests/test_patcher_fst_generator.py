#!/usr/bin/env python3
"""Synthetic tests for native FL Studio Patcher .fst graph generation."""
import struct,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
from patcher_fst_generator import Chunk,PatcherBuildError,_pack_chunk,_pack_group,_parse_chunks,generate
from fl_studio_fst_inspector import iter_events

def varint(n):
    out=bytearray()
    while n>=0x80:out.append((n&0x7f)|0x80);n>>=7
    out.append(n);return bytes(out)
def event(eid,payload):
    return bytes([eid])+(varint(len(payload)) if ((eid>>6)&3)==3 else b"")+payload
def fst(events):
    body=b"".join(event(i,p) for i,p in events)
    return struct.pack("<4sIhHH",b"FLhd",6,0x30,1,96)+b"FLdt"+struct.pack("<I",len(body))+body
def make_template(path,mode="effect"):
    header=bytearray(64);struct.pack_into("<Q",header,0,100)
    kind=1 if mode=="generator" else 0
    pin_in=struct.pack("<QII B i 7s",10,kind,1,2,0,bytes(7))
    pin_out=struct.pack("<QII B i 7s",11,0,0,2,0,bytes(7))
    gi=_pack_group([Chunk(1400,pin_in),Chunk(1402,("Notes" if mode=="generator" else "Audio input").encode("utf-16le")),Chunk(1401,b"")])
    go=_pack_group([Chunk(1400,pin_out),Chunk(1402,"Audio output".encode("utf-16le")),Chunk(1401,b"")])
    chunks=[Chunk(1000,bytes(header)),Chunk(1002,bytes(44)),gi,go]
    if mode=="effect":
        cable=struct.pack("<QQfIB7s",11,10,1.0,2,0,bytes(7))
        chunks.append(_pack_group([Chunk(1300,cable),Chunk(1301,b"")]))
    chunks.append(Chunk(1001,b""))
    state=struct.pack("<I",4)+b"".join(_pack_chunk(c) for c in chunks)
    path.write_bytes(fst([(199,b"20.7.2\x00"),(201,"Patcher".encode("utf-16le")+b"\x00\x00"),(212,bytes(52)),(213,state)]))
def make_plugin(path,name="Fruity Limiter",generator=False):
    wrapper=bytearray(52)
    if generator:struct.pack_into("<I",wrapper,16,0x10)
    path.write_bytes(fst([(199,b"20.7.2\x00"),(201,name.encode("utf-16le")+b"\x00\x00"),
                          (203,name.encode("utf-16le")+b"\x00\x00"),(212,bytes(wrapper)),(213,b"PLUGIN-STATE")]))

class NativePatcherGeneratorTests(unittest.TestCase):
    def test_builds_effect_chain_and_replaces_bypass(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);template=root/"Default.fst";plugin=root/"Limiter.fst";output=root/"rack.fst"
            make_template(template);make_plugin(plugin)
            result=generate(template,[plugin,plugin],output,"effect",["Limiter A","Limiter B"])
            self.assertTrue(output.exists());self.assertEqual(result["mode"],"effect")
            events=list(iter_events(output.read_bytes()[22:]));state=next(p for i,p in events if i==213);chunks=_parse_chunks(state[4:])
            nodes=[c for c in chunks if c.chunk_id==0 and c.children and c.children[0].chunk_id==5000]
            links=[c for c in chunks if c.chunk_id==0 and c.children and c.children[0].chunk_id==1300]
            self.assertEqual(len(nodes),2);self.assertEqual(len(links),3)
            labels=[next(c.payload.decode("utf-16le") for c in n.children if c.chunk_id==5010) for n in nodes]
            self.assertEqual(labels,["Limiter A","Limiter B"])
            header=next(c.payload for c in chunks if c.chunk_id==1000)
            self.assertEqual(struct.unpack_from("<Q",header)[0],106)
    def test_builds_parallel_generator_nodes_from_notes_pin(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);template=root/"Default.fst";plugin=root/"Sytrus.fst";output=root/"gen.fst"
            make_template(template,"generator");make_plugin(plugin,"Sytrus",True)
            result=generate(template,[plugin],output,"generator")
            events=list(iter_events(output.read_bytes()[22:]));state=next(p for i,p in events if i==213);chunks=_parse_chunks(state[4:])
            nodes=[c for c in chunks if c.chunk_id==0 and c.children and c.children[0].chunk_id==5000]
            links=[c for c in chunks if c.chunk_id==0 and c.children and c.children[0].chunk_id==1300]
            self.assertEqual(len(nodes),1);self.assertEqual(len(links),2)
            self.assertEqual(struct.unpack_from("<I",nodes[0].children[0].payload)[0],3)
            self.assertEqual(result["mode"],"generator")
    def test_rejects_non_patcher_template(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);template=root/"wrong.fst";plugin=root/"Limiter.fst";output=root/"out.fst"
            make_plugin(template,"Fruity Limiter");make_plugin(plugin)
            with self.assertRaises(PatcherBuildError):generate(template,[plugin],output)
    def test_rejects_effect_generator_type_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);template=root/"Default.fst";plugin=root/"Sytrus.fst";output=root/"out.fst"
            make_template(template);make_plugin(plugin,"Sytrus",True)
            with self.assertRaises(PatcherBuildError):generate(template,[plugin],output,"effect")
    def test_rejects_malformed_chunk_parent(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);template=root/"Default.fst";plugin=root/"Limiter.fst";output=root/"out.fst"
            make_template(template);make_plugin(plugin);data=bytearray(template.read_bytes());data[-1]^=0xff;template.write_bytes(data)
            with self.assertRaises((PatcherBuildError,ValueError)):generate(template,[plugin],output)
if __name__=="__main__":unittest.main()
