from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io.wavfile import write
import subprocess, random, argparse, concurrent.futures, hashlib, json, shutil, struct, urllib.request, zipfile
SR=48000
root=Path(__file__).resolve().parent
cache=root/'Cache'
bed=cache/'bedroom'
intimate=cache/'intimate'
rng=random.Random(74192)
LANES=['kick','muted snare','rim','hat','half hat','low tom','high tom','crash']

def decode(p):
    try:
        import soundfile as sf
        data,rate=sf.read(p,dtype='float32',always_2d=True)
        if data.shape[1]==1:data=np.repeat(data,2,axis=1)*0.70710678
        if data.shape[1]>2:data=data[:,:2]
        if rate!=SR:
            import math
            g=math.gcd(rate,SR);data=signal.resample_poly(data,SR//g,rate//g,axis=0)
        return data.astype(np.float32)
    except ImportError:
        data=subprocess.check_output(['ffmpeg','-v','error','-i',str(p),'-f','f32le','-ac','2','-ar',str(SR),'-'])
        return np.frombuffer(data,dtype='<f4').copy().reshape(-1,2)

def filt(x,typ,hz):
    return signal.sosfilt(signal.butter(2,hz,btype=typ,fs=SR,output='sos'),x,axis=0).astype(np.float32)

def onset(x):
    env=np.max(np.abs(x),axis=1)
    idx=np.where(env>np.max(env)*.025)[0]
    return x[max(0,int(idx[0])-96):] if len(idx) else x

def peq(x,center,gain,q=.85):
    A=10**(gain/40); w=2*np.pi*center/SR;alpha=np.sin(w)/(2*q);cw=np.cos(w)
    b=[1+alpha*A,-2*cw,1-alpha*A];a=[1+alpha/A,-2*cw,1-alpha/A]
    return signal.lfilter(b,a,x,axis=0).astype(np.float32)

def blend(close,mid,lane):
    # Align the recorded hits in the two microphones, then reduce the room mic.
    close=onset(close);mid=onset(mid)
    n=min(len(close),len(mid),SR//8)
    a=close[:n].mean(axis=1);b=mid[:n].mean(axis=1)
    if lane==0:
        a=filt(a,'lowpass',180);b=filt(b,'lowpass',180)
    else:
        a=filt(a,'lowpass',2200);b=filt(b,'lowpass',2200)
    cor=signal.correlate(a,b,mode='full',method='fft')
    lags=signal.correlation_lags(len(a),len(b))
    ok=np.where(np.abs(lags)<=int(SR*.007))[0]
    i=ok[np.argmax(np.abs(cor[ok]))]
    lag=lags[i]
    if lag>0:mid=np.pad(mid,((lag,0),(0,0)))
    elif lag<0:close=np.pad(close,((-lag,0),(0,0)))
    if cor[i]<0:mid=-mid
    n=max(len(close),len(mid))
    close=np.pad(close,((0,n-len(close)),(0,0)))
    mid=np.pad(mid,((0,n-len(mid)),(0,0)))
    # Weight by peak so the mic blend remains consistent across velocity layers.
    close/=max(1e-6,np.max(np.abs(close)));mid/=max(1e-6,np.max(np.abs(mid)))
    amount=[.84,.85,.77][lane]
    return close*amount+mid*(1-amount)

def process(x,l):
    x=onset(x)
    x=filt(x,'highpass', [26,65,125,350,380,55,80,330][l])
    if l==0:
        x=peq(x,82,2.1,1.05);x=peq(x,2300,-3.3,1.1)
        x=filt(x,'lowpass',5200)
    elif l==1:
        x=peq(x,235,2.5,1.0);x=peq(x,3400,-2.5,.9);x=filt(x,'lowpass',7800)
    elif l==2:
        x=peq(x,3200,-2.4,1.0);x=filt(x,'lowpass',6500)
    elif l in (3,4,7):
        x=peq(x,7000,-2.4,.8);x=filt(x,'lowpass',9500)
    else:
        x=peq(x,1000,-1.8,1.1);x=filt(x,'lowpass',7800)
    # Dampen the room return, but retain the natural initial decay.
    t=np.arange(len(x))/SR
    sustain=[.09,.065,.028,.045,.13,.10,.10,.23][l]
    decay=[5.7,7.0,12.0,10.0,3.8,4.0,4.0,2.0][l]
    x*=np.exp(-np.maximum(0,t-sustain)*decay)[:,None]
    n=min(len(x),round(SR*[.85,.75,.40,.48,1.6,1.55,1.25,2.5][l]))
    x=x[:n].copy()
    f=min(len(x)//3,2400);x[-f:]*=np.linspace(1,0,f)[:,None]
    # Subtle natural placement; the kit remains much narrower than Pop.
    mid=x.mean(axis=1,keepdims=True)
    x=mid+(x-mid)*[.26,.35,.30,.64,.65,.55,.55,.68][l]
    p=[0,0,-.045,-.11,-.11,.095,-.07,.15][l]
    x[:,0]*=1-p;x[:,1]*=1+p
    x[:48]*=np.linspace(0,1,48)[:,None]
    return x

def loadbank():
    bank=[]
    for l in range(8):
        if l==0:
            bank.append(kick_reference())
            continue
        layers=[]
        for layer in range(3):
            row=[]
            for v in range(2):
                suffix=f'{l}_{layer}_{v}.flac'
                m=decode(bed/suffix)
                if l==1:
                    m=blend(decode(intimate/('snaremic_'+suffix)),decode(intimate/('mid_'+suffix)),l)
                elif l==2:
                    m=blend(decode(intimate/('snaremic_'+suffix)),m,l)
                elif l==5:
                    m=decode(intimate/('mid_'+suffix))
                row.append(process(m,l))
            target=[.87,.67,.40,.35,.34,.55,.57,.37][l]*(.28,.61,1.0)[layer]
            mx=max(np.max(np.abs(s)) for s in row)
            row=[s*(target/max(mx,1e-8)) for s in row]
            layers.append(row)
        bank.append(layers)
        print(LANES[l],[[round(float(np.max(np.abs(x))),3) for x in row] for row in layers],flush=True)
    return bank


DRS_URL='https://audizer.com/sample-packs/drs-kit-wav.zip'
DRS_SHA='8eea7d83f9056b3420fb4282b027827284b1c7ec1a6cb17a0f0f88148447d3f9'
drs=cache/'drs'/'DRS Kit - Audizer Free Drum Kit'
POPS=['Kick','Snare','Rim Click','Closed Hat','Half Hat','Floor Tom 1','Rack Tom','Crash Left']
LEVELS=['soft','medium','hard']

def download(url,p):
    p.parent.mkdir(parents=True,exist_ok=True)
    for attempt in range(3):
        try:
            req=urllib.request.Request(url,headers={'User-Agent':'CiapoDrums sample bank builder'})
            with urllib.request.urlopen(req,timeout=100) as response, p.open('wb') as f:
                shutil.copyfileobj(response,f)
            return
        except Exception:
            if attempt==2:raise

def fetch_assets():
    manifest=json.loads((root/'sample_manifest.json').read_text())
    def work(item):
        p=cache/item['file']
        if not p.exists() or p.stat().st_size!=item['size']:
            download(item['url'],p)
        data=p.read_bytes()
        if hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()!=item['sha']:
            raise ValueError('Asset integrity mismatch: '+str(p))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:list(pool.map(work,manifest))
    pack=cache/'drs.zip'
    if not pack.exists():download(DRS_URL,pack)
    if hashlib.sha256(pack.read_bytes()).hexdigest()!=DRS_SHA:raise ValueError('DRS pack integrity mismatch')
    with zipfile.ZipFile(pack) as z:
        for name in z.namelist():
            pp=Path(name)
            if pp.is_absolute() or '..' in pp.parts:raise ValueError('Unexpected archive path')
            if name.endswith('/'):continue
            dest=cache/'drs'/pp
            dest.parent.mkdir(parents=True,exist_ok=True)
            dest.write_bytes(z.read(name))
    (root/'Licenses').mkdir(exist_ok=True)
    shutil.copyfile(drs/'LICENSE.txt',root/'Licenses'/'DRSKit_CC-BY-4.0.txt')
    download('https://raw.githubusercontent.com/sfzinstruments/virtuosity_drums/master/LICENSE',root/'Licenses'/'Virtuosity_CC0.txt')

def kick_reference():
    layers=[]
    for layer,vel in enumerate(LEVELS):
        x=onset(decode(drs/'Kicks'/f'DRS Kit - Kick ({vel}).wav'))
        if layer==1:x=signal.resample_poly(x,5,4,axis=0).astype(np.float32)
        x=filt(x,'highpass',28)
        x=peq(x,74,2.4,.77);x=peq(x,200,-2.,.95);x=peq(x,2500,-1.25,1.05)
        x=filt(x,'lowpass',8200)
        t=np.arange(len(x))/SR
        x*=np.exp(-np.maximum(0,t-.17)*2.1)[:,None]
        m=x.mean(axis=1,keepdims=True)
        x=m+(x-m)*.35
        n=min(len(x),round(.95*SR));x=x[:n].copy()
        fade=min(len(x)//3,2400);x[-fade:]*=np.linspace(1,0,fade)[:,None]
        x[:30]*=np.linspace(0,1,30)[:,None]
        x*=.93*(.29,.62,1.)[layer]/max(np.max(np.abs(x)),1e-8)
        layers.append([x])
    return layers

def pop_shape(x,l):
    # This is the processing used in the approved Pop preview.
    x=onset(x)
    x=filt(x,'highpass',28 if l==0 else (55 if l in (1,5,6) else 120 if l==2 else 240))
    n=min(len(x),round(SR*[1.15,1.3,.72,.95,3.8,2.4,2.,5.8][l]))
    y=x[:n].copy()
    a=min(len(y),max(10,round(SR*.001)))
    y[:a]*=np.linspace(0,1,a)[:,None]
    fade=min(len(y)//3,round(SR*.09))
    if fade>0:y[-fade:]*=np.linspace(1,0,fade)[:,None]**1.3
    return y

def pop_bank():
    bank=[]
    for l,name in enumerate(POPS):
        rows=[]
        for layer,vel in enumerate(LEVELS):
            p=next(drs.glob(f'*/DRS Kit - {name} ({vel}).wav'))
            x=pop_shape(decode(p),l)
            x*=([.88,.8,.50,.48,.42,.67,.67,.47][l]*(.29,.62,1.)[layer])/max(np.max(np.abs(x)),1e-8)
            rows.append([x])
        bank.append(rows)
    return bank

def write_bank(out):
    kits=[loadbank(),pop_bank()]
    samples=[(k,l,layer,rr,x) for k,kit in enumerate(kits) for l,lan in enumerate(kit) for layer,row in enumerate(lan) for rr,x in enumerate(row)]
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('wb') as f:
        f.write(b'CD02')
        f.write(struct.pack('<II',SR,len(samples)))
        for k,l,layer,rr,x in samples:
            if not np.all(np.isfinite(x)) or x.shape[1]!=2 or not len(x):raise ValueError('Invalid sample')
            f.write(struct.pack('<IIIII',k,l,layer,rr,len(x)))
            pcm=np.round(np.clip(x,-1,1)*32767).astype('<i2')
            f.write(pcm.tobytes())
    for old in out.parent.glob('drumbank_*.bin'):old.unlink()
    with out.open('rb') as f:
        i=0
        while True:
            block=f.read(1024*1024)
            if not block:break
            (out.parent/f'drumbank_{i:02d}.bin').write_bytes(block)
            i+=1
    print('Embedded',len(samples),'recorded stereo hits;',out.stat().st_size,'bytes in',i,'chunks',flush=True)

if __name__=='__main__':
    args=argparse.ArgumentParser()
    args.add_argument('--offline',action='store_true',help='Use already downloaded assets')
    args.add_argument('--output',type=Path,default=root.parent/'Generated'/'drumbank.bin')
    opts=args.parse_args()
    if not opts.offline:fetch_assets()
    write_bank(opts.output)
