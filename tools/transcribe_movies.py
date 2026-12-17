from pathlib import Path
import subprocess,json
import imageio_ffmpeg
from faster_whisper import WhisperModel
from catalog import GAME,OUT
ff=imageio_ffmpeg.get_ffmpeg_exe()
wavs=OUT/'movie_audio';wavs.mkdir(exist_ok=True)
model=WhisperModel('small.en', device='cpu', compute_type='int8',cpu_threads=6)
for p in sorted((GAME/'movies').glob('*.rmv')):
    if p.stat().st_size<5000:continue
    target=OUT/(p.stem.lower()+'.asr.json')
    if target.exists():continue
    wav=wavs/(p.stem.lower()+'.wav')
    subprocess.run([ff,'-y','-v','error','-i',str(p),'-map','0:a:0','-ac','1','-ar','16000',str(wav)],check=True)
    segs,info=model.transcribe(str(wav),language='en',word_timestamps=True,beam_size=5,vad_filter=True)
    rows=[{'start':s.start,'end':s.end,'text':s.text,'words':[{'start':w.start,'end':w.end,'word':w.word,'probability':w.probability} for w in s.words]} for s in segs]
    target.write_text(json.dumps(rows,indent=2));print(p.stem,json.dumps(rows),flush=True)
