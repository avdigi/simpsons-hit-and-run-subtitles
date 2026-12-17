"""RADP decoder, following the documented IMA layout (20 bytes -> 32 samples)."""
import struct
import numpy as np
STEP=np.array([7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767],dtype=np.int32)
INDEX=np.array([-1,-1,-1,-1,2,4,6,8]*2)
def decode(data, multiply=False):
    channels,bits,rate=struct.unpack_from('<III',data,8)
    assert bits==16 and data[:4]==b'RSD4'
    if data[4:8]==b'PCM ':return np.frombuffer(data[2048:],dtype='<i2').reshape(-1,channels).copy(),rate
    assert data[4:8]==b'RADP'
    blocks=np.frombuffer(data[2048:],dtype=np.uint8).reshape(-1,20*channels)
    output=np.empty((len(blocks),32,channels),dtype='<i2')
    for ch in range(channels):
        header=blocks[:,ch*4:ch*4+4].copy().view('<i2').reshape(-1,2).astype(np.int32)
        index=np.clip(header[:,0],0,88);hist=header[:,1]
        for i in range(32):
            code=(blocks[:,4*channels+(i//2)*channels+ch]>>(4*(i%2)))&15
            step=STEP[index]
            if multiply:delta=((code&7)*2+1)*step//8
            else:delta=(step>>3)+np.where(code&1,step>>2,0)+np.where(code&2,step>>1,0)+np.where(code&4,step,0)
            hist=np.clip(hist+np.where(code&8,-delta,delta),-32768,32767)
            index=np.clip(index+INDEX[code],0,88);output[:,i,ch]=hist
    return output.reshape(-1,channels),rate

def fingerprint(samples):
    h=0
    for s in samples:h=(h*65599+(int(s)&65535)+1)&0xffffffffffffffff
    return h
