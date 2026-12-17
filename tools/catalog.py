"""Read the supplied transcript and the actual RCF 1.2 directory; no game edits."""
from pathlib import Path
import re, struct, json, hashlib
ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / 'The Simpsons - Hit & Run'
OUT = Path(__file__).resolve().parents[1] / 'data'
def key32(name):
    h = 0
    for c in name.encode('ascii'):
        h = (31*h + (c+32 if c<97 else c)) & 0xffffffff
    return h

def archive(path):
    b = path.read_bytes()
    assert b[:22] == b'RADCORE CEMENT LIBRARY' and b[32:36] == bytes([1,2,0,1])
    directory, = struct.unpack_from('<I',b,44)
    count, names = struct.unpack_from('<II', b, directory)
    entries = {h:(o,s) for h,o,s in struct.iter_unpack('<III', b[directory+16:directory+16+12*count])}
    nc, = struct.unpack_from('<I',b,names); assert nc == count
    pos = names+8
    result=[]
    for _ in range(nc):
        length, = struct.unpack_from('<I',b,pos);pos+=4
        name = b[pos:pos+length].split(b'\0')[0].decode('ascii');pos+=length+4
        o,s=entries[key32(name)]
        assert o+s<=len(b)
        result.append((name,o,s))
    return b,result

def unescape(s):return re.sub(r'\\([\\`*_{}\[\]()#+\-.!|>])',r'\1',s).strip()
def transcript():
    text=(ROOT/'Copy of dialog.rcf.md').read_text()
    rows={};movies={};speaker='';section='';uncertain={};status=''
    for line in text.splitlines():
        if line.startswith('### '): status=line[4:]
        elif line.startswith('## '):
            section=unescape(line[3:]);m=re.match(r'(.+?) \((.+)\)$',section)
            if m:speaker=m[2]
            if section.startswith('fmv'):movies[section.split()[0].lower()]=[]
        elif line.startswith('* ') and section=='To fix later':uncertain[unescape(line[2:])]=status
        elif line.startswith('| '):
            cells=re.split(r'(?<!\\)\|',line)[1:-1]
            if len(cells)!=2:raise ValueError(line)
            name,caption=map(unescape,cells)
            if name == 'w_aidestroy_apu_thrill':name='w_aidestroy_apu_thrilling'
            if name=='Filename' or name.startswith(':'):continue
            # The source mistypes all traffic2 filenames as vm1; archive uses vm2.
            if section.startswith('traffic2 '):name=name.replace('_vm1_', '_vm2_')
            # Reject ambiguous duplicates.
            if name in rows:
                assert rows[name]['text'] == f'{speaker}: {caption}' or rows[name]['text'] == caption, name
                continue
            if section!='Conversations':caption=f'{speaker}: {caption}'
            rows[name]={'id':name,'text':caption,'source_status':uncertain.get(name,'supplied transcript')}
        elif section.startswith('fmv') and line.strip():movies[section.split()[0].lower()].append(unescape(line))
    return rows,movies

def main():
    OUT.mkdir(exist_ok=True)
    rows,movies=transcript();b,files=archive(GAME/'dialog.rcf');lines=[];missing=[]
    for name,offset,size in files:
        stem=Path(name.replace('\\','/')).stem
        if stem not in rows:missing.append(name);continue
        row=dict(rows[stem]);channels,bits,rate=struct.unpack_from('<III',b,offset+8)
        assert b[offset:offset+8]==b'RSD4RADP' and channels==1 and bits==16
        frames=(size-2048)//20; assert (size-2048)%20==0
        row.update(path=name,archive_offset=offset,archive_size=size,rate=rate,samples=frames*32,duration=frames*32/rate)
        lines.append(row)
    report={'archive_entries':len(files),'transcript_entries':len(rows),'matched':len(lines),'missing':missing,'unused_transcript_entries':sorted(set(rows)-{x['id'] for x in lines}),'uncertain':[x for x in lines if x['source_status']!='supplied transcript'],'dialog_rcf_sha256':hashlib.sha256(b).hexdigest(),'runtime_verified':False}
    (OUT/'catalog.json').write_text(json.dumps(lines,ensure_ascii=False,indent=2)+'\n')
    (OUT/'movie_transcripts.json').write_text(json.dumps(movies,ensure_ascii=False,indent=2)+'\n')
    (OUT/'coverage.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k!='uncertain'},indent=2))
    assert not missing
if __name__=='__main__':main()
