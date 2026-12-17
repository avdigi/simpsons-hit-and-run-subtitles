"""Data coverage and decoder checks against the real game and independent FFmpeg."""
import sys,json,struct,subprocess,tempfile,random
from pathlib import Path
import numpy as np
import imageio_ffmpeg
from catalog import *
from audio import decode,fingerprint
from build_data import DEST

def main():
    report=json.loads((OUT/'build-report.json').read_text());rows=json.loads((OUT/'runtime_tracks.json').read_text());source,_=transcript()
    assert report['dialogue_tracks']==3885 and not report['unidentified_tracks']
    assert {r['id'] for r in rows[:3885]}==set(source)
    assert len({r['id'] for r in rows})==len(rows)
    binary=(DEST/'signatures.bin').read_bytes();assert binary[:8]==b'SHARSIG1'
    count,=struct.unpack_from('<I',binary,8);assert len(binary)==12+count*16
    signatures={h:(i,o) for h,i,o in struct.iter_unpack('<QII',binary[12:])}
    for h,(i,o) in signatures.items():assert 0<=i<len(rows) and 0<=o<=rows[i]['samples']-32
    for r in rows:
        assert r['pages'],r['id']
        for p in r['pages']:assert 0<=p['start']<p['end']<=r['samples']/r['rate']+.01,(r['id'],p)
    b,files=archive(GAME/'dialog.rcf');byname={n:(o,s) for n,o,s in files}
    sample=random.Random(5823).sample(rows[:3885],24)
    sample+= [r for r in rows if '_vm2_' in r['id']][:2]
    decoder_checks=[]
    with tempfile.TemporaryDirectory() as temp:
        for r in sample:
            o,s=byname[r['path']];raw=b[o:o+s];p=Path(temp)/'clip.rsd';p.write_bytes(raw);pcmfile=Path(temp)/'clip.pcm'
            subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),'-y','-v','error','-i',str(p),'-f','s16le',str(pcmfile)],check=True)
            reference=pcmfile.read_bytes();ours,rate=decode(raw,True);assert ours.tobytes()==reference,r['id']
            mono=np.frombuffer(reference,dtype='<i2');hits=[]
            for offset in range(0,min(len(mono)-32,rate),128):
                found=signatures.get(fingerprint(mono[offset:offset+32]))
                if found:hits.append(found)
            assert hits,r['id']
            targets={rows[i]['id'] for i,o in hits}
            expected=report['exact_audio_aliases'].get(r['id'],r['id'])
            assert expected in targets,(r['id'],expected,targets)
            decoder_checks.append(r['id'])
    cues=json.loads((OUT/'movie_cues.json').read_text())
    for movie in report['movies']:
        p=next(p for p in (GAME/'movies').glob('*.rmv') if p.stem.lower()==movie);data=p.read_bytes()[:44]
        frames,=struct.unpack_from('<I',data,8);rate,div=struct.unpack_from('<II',data,28);duration=frames*div/rate
        mc=[c for c in cues if c['movie']==movie];assert mc
        for c in mc:assert 0<=c['start']<c['end']<=duration,(movie,c,duration)
    result={'dialogue_entries_covered':3885,'independent_ffmpeg_decoder_and_recognition_checks':decoder_checks,'signature_records':count,'movie_cues_checked':len(cues),'passes':True}
    (OUT/'verification.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
if __name__=='__main__':main()
