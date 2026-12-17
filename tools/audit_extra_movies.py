from catalog import *
from faster_whisper import WhisperModel
model=WhisperModel('medium.en',device='cpu',compute_type='int8',cpu_threads=6)
for name in ['intro','fmv8','tele','loot','credits']:
    target=OUT/'review'/('movie__'+name+'.json')
    if target.exists():continue
    segs,info=model.transcribe(str(OUT/'movie_audio'/(name+'.wav')),language='en',word_timestamps=True,vad_filter=False,beam_size=1,max_new_tokens=128,condition_on_previous_text=False)
    rows=[{'start':s.start,'end':s.end,'text':s.text,'no_speech_prob':s.no_speech_prob,'avg_logprob':s.avg_logprob} for s in segs]
    target.write_text(json.dumps(rows,indent=2));print(name,rows,flush=True)
