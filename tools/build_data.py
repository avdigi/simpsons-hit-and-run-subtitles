"""Build the installable subtitle database. Run catalog.py and align_movies.py first."""
from catalog import *
from audio import decode,fingerprint
import numpy as np
from difflib import SequenceMatcher
DEST=OUT.parent/'package/Subtitles'

def pages(text,start,end,limit=110):
    speaker,sep,body=text.partition(': ')
    prefix=speaker+sep if sep else '';body=body if sep else text
    words=body.split();chunks=[];current=[]
    for word in words:
        if current and len(prefix+' '.join(current+[word]))>limit:chunks.append(current);current=[]
        current.append(word)
    if current:chunks.append(current)
    lengths=[len(' '.join(c)) for c in chunks];total=sum(lengths);pos=start;result=[]
    for chunk,length in zip(chunks,lengths):
        finish=pos+(end-start)*length/total
        result.append({'start':round(pos,4),'end':round(finish,4),'text':prefix+' '.join(chunk)});pos=finish
    return result

def normalize(s):return re.sub('[^a-z0-9 ]','',s.lower())

def extra_tracks(catalog):
    result=[];review=[]
    overrides=json.loads((OUT/"supplemental_cues.json").read_text())
    # Only sources known to contain character vocals; ASR alone hallucinates speech in UI sounds.
    labels={'fe_gag_barney':'Barney: [burps]','fe_gag_homer_nightmare':'Homer: Cobras! Ah! Cobras!',
    'fe_gag_frink':'Professor Frink: [exclaims]','fe_gag_homer_scratchbum':'Homer: [grunts]',
    'fe_gag_homer_scratchhead':'Homer: [grunts]','fe_gag_homer_yawn':'Homer: [yawns]',
    'fe_gag_maggie':'Maggie: [sucks pacifier]','fe_homer_gag':'Homer: [grunts]',
    'fe_homer_scratch':'Homer: [grunts]','fe_homer_stretch':'Homer: [groans]',
    'gag_s_h1':'Homer: [grunts]','mo_gag_barney_drinking':'Barney: [burps]',
    'mo_gag_barney_sleeps':'Barney: [snores]','mo_gag_barney_varnish':'Barney: [burps]',
    'mo_gag_barney_drinking_friends':'Barney: [burps]','mo_gag_barney_varnish_friends':'Barney: [burps]',
    'gag_sc_4':"I'll cobble your mockers!",'gag_beem':'Bumblebee Man: ¡Ay, ay, ay! ¿Por qué es tan cruel el mundo?',
    'gag_bed':'[laughing]','gag_pig_01':'Willie: [shouts]','gag_pig_02':'Willie: [shouts]','gag_pig_03':'Willie: [shouts]',
    'scream_01':'[scream]','scream_05':'[scream]','ghost_playground_03':'[overlapping ghostly voices]',
    'ghost_playground_04':'[ghostly voice]','busted_halloween':'[evil laughter] Ow, my ass!'}
    prefixes={'fe_gag_grandpa':'Grampa','fe_gag_nick':'Dr. Nick','fe_gag_snake':'Snake','fe_gag_moleman':'Hans Moleman',
    'ad_gag_otto_playing_slot_cars':'Otto','ad_gag_willie_chases_after_pig':'Willie','dmv_gag_willie_chaes_after_pig':'Willie','dmv_gag_willie_chaes_afterpig':'Willie',
    'gag_s1':'Grampa','gag_s3':'Grampa','gag_s4':'Grampa','gag_s5':'Grampa','gag_jasp_01':'Jasper','gag_jasp_02':'Jasper','gag_jasp_03':'Jasper',
    'gag_k_k1':'Kearney','gag_k_m1':'Milhouse','gag_k_n1':'Squeaky-Voiced Teen','gag_k_n2':'Nelson','gag_k_sr':'Ralph',
    'gag_buly':'Kearney','gag_alm2':'Alarm','gag_will':'Willie','gag_tv':'Kent Brockman','gag_tv_02':'Kent Brockman','gag_tv_03':'Kent Brockman','gag_tv_04':'Kent Brockman'}
    # Extra gag files reuse some transcript lines, under unrelated asset names.
    aliases={f'gag_lvl2_dump_0{i}':f'w_doorbell_oto_seaside0{j}' for i,j in [(1,1),(2,2),(3,3),(4,4),(5,6),(6,5)]}
    aliases.update({f'gag_lvl6_dump_0{i}':f'w_doorbell_brn_dumpster0{j}' for i,j in [(1,1),(2,2),(3,3),(4,4),(5,4),(6,5)]})
    aliases.update({f'gag_shel_0{i}':f'w_doorbell_{ch}_shelter0{j}' for i,ch,j in [(1,'rod',1),(2,'rod',2),(3,'todd',1),(4,'todd',2),(5,'todd',3),(6,'todd',4)]})
    labels.update({'gag_k_n2':'Nelson: [grunts] Ha-ha!', 'gag_ralf':'Ralph: My pee came out!', 'gag_sc_2':'Ralph: My pee came out!',
      'gag_burn':'[shouts indistinctly] [grunts]', 'sh_gag_grampa_sleeps':'Grampa: [snores]', 'sh_gag_grampa_sleeps2':'Grampa: [snores]',
      'sh_gag_grandpa_sleeps':'Grampa: [snores]', 'sh_gag_grandpa_sleeps2':'Grampa: [snores]'})
    byid={r['id']:r for r in catalog}
    for p in sorted((OUT/'extra').glob('*.json')):
        r=json.loads(p.read_text());stem=Path(r['path'].replace('\\','/')).stem
        nis=r['archive']=='nis.rcf';gag='\\interactive_props\\' in r['path'];vocal='ghost_' in stem or stem.startswith('scream_') or stem=='busted_halloween'
        if not(nis or gag or vocal) or stem=='phonebusy':continue
        duration=r['samples']/r['rate'];segs=r['segments'];pg=[]
        reviewfile=OUT/'review'/(r['id']+'.json')
        if reviewfile.exists():
            revised=json.loads(reviewfile.read_text())
            if any(len(x['text'].strip().split())>=3 and x['avg_logprob']>-.85 and x['no_speech_prob']<.6 for x in revised):segs=revised
        status='machine transcript; review required'
        if stem in overrides['cues']:
            for start,end,text in overrides['cues'][stem]:
                pg+=pages(text,max(0,start),min(duration,end))
            status=overrides['status']
        elif stem in aliases and aliases[stem] in byid:
            start=max(0,min((x['start'] for x in segs),default=0));end=min(duration,max((x['end'] for x in segs),default=duration));pg=pages(byid[aliases[stem]]['text'],start,max(start+.05,end));status='reused supplied transcript; timing estimated'
        elif stem in labels:
            pg=pages(labels[stem],0,duration);status='supplemental caption; review required'
        else:
            for seg in segs:
                if seg['no_speech_prob']>.65 or seg['avg_logprob']<-.9:continue
                text=seg['text'].strip()
                if text.lower() in ['thank you.','thank you very much.','thanks for watching!','thanks for watching.','thank you for watching!','thank you for watching.','go!','bang!','you','you.','...']:continue
                best=max(catalog,key=lambda row:SequenceMatcher(None,normalize(text),normalize(row['text'].split(': ',1)[-1])).ratio())
                score=SequenceMatcher(None,normalize(text),normalize(best['text'].split(': ',1)[-1])).ratio()
                if score>.85 and len(text)>15:text=best['text'];status='matched supplied transcript; supplemental timing'
                elif stem in prefixes:text=prefixes[stem]+': '+text
                pg+=pages(text,max(0,seg['start']),min(duration,max(seg['end'],seg['start']+.3)))
        if not pg:
            # Keep unresolved vocal-looking NIS explicitly in the audit; do not invent a transcript.
            if nis:review.append({'path':r['path'],'reason':'No reliable speech transcription; requires listening'})
            continue
        r['pages']=pg;r['source_status']=status;r['text']=' '.join(x['text'] for x in pg);result.append(r)
        if 'review' in status:review.append({'path':r['path'],'reason':status})
    (OUT/'supplemental-review.json').write_text(json.dumps(review,indent=2))
    return result

def movie_pages():
    rows=[]
    for p in sorted(OUT.glob('*.aligned.json')):
        movie=p.name.split('.')[0];r=json.loads(p.read_text());speakers=json.loads((OUT/(movie+'.speakers.json')).read_text())
        assert len(r['segments'])==len(speakers),(movie,len(r['segments']),len(speakers))
        for seg,speaker in zip(r['segments'],speakers):
            chunks=[];current=[]
            for w in seg['words']:
                if current and (len(''.join(x['word'] for x in current))+len(w['word'])+len(speaker)>104 or w['start']-current[-1]['end']>1.2):chunks.append(current);current=[]
                current.append(w)
            if current:chunks.append(current)
            for chunk in chunks:
                start=float(chunk[0]['start']);end=max(start+.5,float(chunk[-1]['end'])+.12)
                rows.append({'movie':movie,'start':round(start,3),'end':round(end,3),'text':speaker+': '+''.join(w['word'] for w in chunk).strip()})
    # Nonverbal voices present in the source but removed for word alignment.
    # These short intervals are estimates between adjacent aligned utterances.
    for movie,start,end,text in [('fmv1a',35.1,37.4,'Homer: [salivates]'),
      ('fmv4',8.7,9.55,'Marge: [grunts]'),
      ('fmv5',121.15,122.6,'Kang and Kodos: [laugh evilly]'),
      ('fmv6',28.2,30.65,'Kang and Kodos: [laugh evilly]'),
      ('fmv7',71.1,78.0,'[aliens cheering]')]:
        rows.append(dict(movie=movie,start=start,end=end,text=text))
    return sorted(rows,key=lambda r:(r['movie'],r['start']))

def main():
    DEST.mkdir(parents=True,exist_ok=True)
    catalog=json.loads((OUT/'catalog.json').read_text());rows=[]
    for r in catalog:
        r=dict(r)
        fixes=json.loads((OUT/'transcript_corrections.json').read_text()).get(r['id'])
        if fixes:
            for old,new in fixes['replace']:r['text']=r['text'].replace(old,new)
            r['source_status']=fixes['status']
        r['text']=r['text'].replace('???','[unclear]')
        r.update(archive='dialog.rcf',channels=1,pages=pages(r['text'],0,r['duration']));rows.append(r)
    rows+=extra_tracks(catalog)
    databases={a:archive(GAME/a)[0] for a in {r['archive'] for r in rows}}
    sigs={};ambiguous={};counts=[0]*len(rows);canonical={};aliases={};rejected=set()
    for index,r in enumerate(rows):
        b=databases[r['archive']];raw=b[r['archive_offset']:r['archive_offset']+r['archive_size']]
        for variant in ([False,True] if raw[4:8]==b'RADP' else [False]):
            pcm,rate=decode(raw,variant)
            if pcm.shape[1]!=1:continue
            mono=pcm[:,0]
            digest=hashlib.sha256(pcm.tobytes()).digest()
            if not variant:
                if digest in canonical:
                    aliases[index]=canonical[digest]
                    break
                canonical[digest]=index
            offsets=sorted(set(range(0,min(len(mono)-31,rate),128))|set(range(0,len(mono)-31,1024)))
            for offset in offsets:
                chunk=mono[offset:offset+32]
                if int(chunk.max())-int(chunk.min())<80:continue
                h=fingerprint(chunk)
                if h in rejected:continue
                if h in sigs and sigs[h]!=(index,offset):
                    previous,previous_offset=sigs[h]
                    ambiguous.setdefault(h,set()).update([previous,index])
                    if previous==index:
                        rejected.add(h);del sigs[h]
                    elif r['samples']<rows[previous]['samples']:
                        sigs[h]=(index,offset)
                    continue
                sigs[h]=(index,offset)
        if index%500==0:print('fingerprints',index,flush=True)
    # Exact duplicate recordings are inherently indistinguishable at the PCM layer.
    # Expose every alias in the audit, preserve stable ordering, and do not count as unique identification.
    for i,_ in sigs.values():counts[i]+=1
    alias_indices=set(aliases)
    unmatched=[rows[i]['id'] for i,n in enumerate(counts) if not n and i not in alias_indices]
    assert not unmatched,unmatched
    with (DEST/'signatures.bin').open('wb') as f:
        f.write(b'SHARSIG1'+struct.pack('<I',len(sigs)))
        for h,(i,o) in sorted(sigs.items()):f.write(struct.pack('<QII',h,i,o))
    with (DEST/'tracks.tsv').open('w') as f:
        for r in rows:f.write(f"{r['id']}\t{r['rate']}\t{r['samples']}\t{r['channels']}\t{r['source_status']}\n")
    with (DEST/'pages.tsv').open('w',encoding='utf-8') as f:
        for i,r in enumerate(rows):
            for p in r['pages']:f.write(f"{i}\t{p['start']}\t{p['end']}\t{p['text']}\n")
    mp=movie_pages();assert len({r['movie'] for r in mp})==7
    with (DEST/'movies.tsv').open('w',encoding='utf-8') as f:
        for p in mp:f.write(f"{p['movie']}\t{p['start']}\t{p['end']}\t{p['text']}\n")
    (OUT/'movie_cues.json').write_text(json.dumps(mp,ensure_ascii=False,indent=2))
    (OUT/'runtime_tracks.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2))
    report={'tracks':len(rows),'dialogue_tracks':len(catalog),'supplemental_tracks':len(rows)-len(catalog),'signatures':len(sigs),'shared_signature_groups':len(ambiguous),'tracks_without_unique_signature':[rows[i]['id'] for i,n in enumerate(counts) if not n],'unidentified_tracks':unmatched,'exact_audio_aliases':{rows[i]['id']:rows[j]['id'] for i,j in aliases.items()},'movies':sorted({p['movie'] for p in mp}),'movie_cues':len(mp),'runtime_verified':False}
    (OUT/'build-report.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
if __name__=='__main__':main()
