import json,re,wave
import numpy as np
import stable_whisper
from catalog import OUT
model=stable_whisper.load_faster_whisper('small.en',device='cpu',compute_type='int8',cpu_threads=6)
transcripts=json.loads((OUT/'movie_transcripts.json').read_text())
for movie,lines in transcripts.items():
    target=OUT/(movie+'.aligned.json')
    if target.exists():continue
    text=[];speakers=[]
    for line in lines:
        if ': ' not in line:continue
        speaker,speech=line.split(': ',1)
        speech=re.sub(r'\[[^\]]+\]','',speech).strip()
        if speech:text.append(speech);speakers.append(speaker)
    with wave.open(str(OUT/'movie_audio'/(movie+'.wav')),'rb') as w:audio=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').astype(np.float32)/32768
    result=model.align(audio,'\n'.join(text),language='en',original_split=True,regroup=False,nonspeech_skip=None,verbose=None)
    result.save_as_json(str(target))
    (OUT/(movie+'.speakers.json')).write_text(json.dumps(speakers))
    print(movie,[(s.start,s.end,s.text) for s in result.segments],flush=True)
