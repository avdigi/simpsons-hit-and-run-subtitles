from catalog import *
from audio import decode
from faster_whisper import WhisperModel
import wave
model=WhisperModel('medium.en',device='cpu',compute_type='int8',cpu_threads=6)
folder=OUT/'review';folder.mkdir(exist_ok=True)
b,_=archive(GAME/'dialog.rcf');uncertain=json.loads((OUT/'coverage.json').read_text())['uncertain']
inputs=[]
for r in uncertain:
    pcm,rate=decode(b[r['archive_offset']:r['archive_offset']+r['archive_size']]);p=folder/(r['id']+'.wav')
    with wave.open(str(p),'wb') as w:w.setnchannels(1);w.setsampwidth(2);w.setframerate(rate);w.writeframes(pcm.tobytes())
    inputs.append((r['id'],p))
for p in (OUT/'extra').glob('*.json'):
    r=json.loads(p.read_text());stem=Path(r['path'].replace('\\','/')).stem
    if r['archive']=='nis.rcf' or ('\\interactive_props\\' in r['path'] and (r['segments'] or any(x in stem for x in ['shel','dump','tv','jasp','beem','buly','will','burn']))) or 'ghost_' in stem:inputs.append((r['id'],p.with_suffix('.wav')))
for name,p in inputs:
    target=folder/(name+'.json')
    if target.exists():continue
    segs,info=model.transcribe(str(p),language='en',word_timestamps=True,vad_filter=False,beam_size=1,best_of=1,max_new_tokens=96,condition_on_previous_text=False)
    rows=[{'start':s.start,'end':s.end,'text':s.text,'avg_logprob':s.avg_logprob,'no_speech_prob':s.no_speech_prob} for s in segs]
    target.write_text(json.dumps(rows,indent=2));print(name,rows,flush=True)
