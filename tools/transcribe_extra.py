from catalog import *
from audio import decode
import wave,subprocess
import imageio_ffmpeg
from faster_whisper import WhisperModel
ff=imageio_ffmpeg.get_ffmpeg_exe();dest=OUT/'extra';dest.mkdir(exist_ok=True)
model=WhisperModel('small.en',device='cpu',compute_type='int8',cpu_threads=4)
for arc in ['nis.rcf','soundfx.rcf','ambience.rcf','carsound.rcf']:
    b,files=archive(GAME/arc)
    for name,o,s in files:
        if any(lang in name for lang in ['\\french\\','\\german\\','\\spanish\\']) or not name.endswith('.rsd'):continue
        stem=arc[:-4]+'__'+name.replace('\\','__')[:-4];target=dest/(stem+'.json')
        if target.exists():continue
        data,rate=decode(b[o:o+s]);wav=dest/(stem+'.wav')
        with wave.open(str(wav),'wb') as w:
            w.setnchannels(data.shape[1]);w.setsampwidth(2);w.setframerate(rate);w.writeframes(data.tobytes())
        segs,info=model.transcribe(str(wav),language='en',word_timestamps=True,vad_filter=True,beam_size=3,condition_on_previous_text=False)
        segments=[{'start':x.start,'end':x.end,'text':x.text,'no_speech_prob':x.no_speech_prob,'avg_logprob':x.avg_logprob} for x in segs]
        row={'id':stem,'archive':arc,'path':name,'archive_offset':o,'archive_size':s,'samples':len(data),'rate':rate,'channels':data.shape[1],'segments':segments}
        target.write_text(json.dumps(row,indent=2));print(stem,segments,flush=True)
