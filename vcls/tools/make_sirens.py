"""Makes assets/whelen from Jefflix's recordings (links in assets/whelen/README.md), as wail, yelp, piercer and horn.wav in the
current folder: 48 kHz, 16 bit, mono. Finds where whole rounds repeat, cuts there, adds the speaker and the street."""
import numpy as np, scipy.io.wavfile as w, scipy.signal as s, subprocess, os
R=48000; res={}
def load(n): return w.read(n+'.wav')[1]/32768.0
def match(x,a,lag,win,span):
    # best lag near LAG so the wave around a+lag lies on the wave around a
    ref=x[a-win:a+win]; c=[]
    seg=x[a+lag-win-span:a+lag+win+span]
    num=s.fftconvolve(seg,ref[::-1],'valid'); e=np.sqrt(np.convolve(seg**2,np.ones(2*win),'valid')*(ref**2).sum())
    k=int(np.argmax(num/e)); return lag-span+k, float((num/e)[k])
def period(x,lo,hi):
    # of the pitch: zero crossings of the lowpassed wave, by their rate
    b=s.sosfiltfilt(s.butter(4,[300,2100],'bandpass',fs=R,output='sos'),x[:40*R]); an=np.unwrap(np.angle(s.hilbert(b))); f=np.diff(an)*R/2/np.pi
    f=s.sosfiltfilt(s.butter(2,60,fs=R,output='sos'),f)[::48]; f=f-f.mean(); ac=s.fftconvolve(f,f[::-1])[len(f)-1:]
    i=int(np.argmax(ac[int(lo*1000):int(hi*1000)]))+int(lo*1000); return i/1000,f
for n,lo,hi,secs in (('wail',3,7,10),('yelp',.25,.6,8),('piercer',.05,.11,5)):
    x=load(n); T,f=period(x,lo,hi); cyc=round(secs/T); base=10*R
    best=(-1,)
    for a in range(base,base+int(T*R),max(1,int(T*R)//60)):
        for k in range(max(1,cyc-(3 if n!='wail' else 1)),cyc+(4 if n!='wail' else 2)):
            lag,c=match(x,a,int(k*T*R),720,int(min(.02*k+.01,.06)*R))
            if c>best[0]: best=(c,a,lag,k)
    print(n,'cycle',T,'s, best join',best, 'loop',best[2]/R,'s')
    res[n]=best
x=load('horn'); best=(-1,)
for k in range(2*R,6*R,400):
    lag,c=match(x,10*R,k,1500,300)
    if c>best[0]: best=(c,10*R,lag,1)
print('horn',best,best[2]/R); res['horn']=best
OUT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','assets','whelen'); rng=np.random.default_rng(6); J=res
def ring(x,ir): # round and round: what the loop's end leaves behind is under its start
    n=len(x); h=np.zeros(n); 
    for i in range(0,len(ir),n): h[:len(ir[i:i+n])]+=ir[i:i+n]
    return np.fft.irfft(np.fft.rfft(x)*np.fft.rfft(h),n)
def filt(x,sos):
    y=s.sosfilt(sos,np.tile(x,3)); return y[len(x):2*len(x)]
# a street: the sound itself, then house fronts, each duller and quieter
ir=np.zeros(int(.55*R)); ir[0]=1
t=np.arange(len(ir))/R
tail=rng.normal(0,1,len(ir))*np.exp(-t/.13)*(t>.035); tail=s.sosfilt(s.butter(2,[350,2600],'bandpass',fs=R,output='sos'),tail); tail*=10**(-15/20)/np.sqrt((tail**2).sum())
ir+=tail
for ms,db in ((31,-17),(67,-20),(118,-23)): ir[int(ms*R/1000)]+=10**(db/20)
horn=s.butter(2,320,'highpass',fs=R,output='sos'); top=s.butter(1,5200,'lowpass',fs=R,output='sos') # a 100 watt horn speaker behind the grille
for n,out in (('wail','wail'),('yelp','yelp'),('piercer','pierce'),('horn','airhorn')):
    x=w.read(n+'.wav')[1]/32768.; c,a,lag,k=J[n]; y=x[a:a+lag].copy()
    f=480; r=np.linspace(0,1,f); y[:f]=y[:f]*r+x[a+lag:a+lag+f]*(1-r) # and the last bit of difference faded over
    if n!='horn':
        b=filt(y,s.butter(4,[300,2100],'bandpass',fs=R,output='sos')); an=np.unwrap(np.angle(s.hilbert(np.tile(b,3)))); fr=s.sosfiltfilt(s.butter(2,40 if n!='piercer' else 120,fs=R,output='sos'),np.diff(an)*R/2/np.pi)[lag:2*lag]
        print(out,'pitch %.0f to %.0f Hz'%(fr.min(),fr.max()),end='; ')
        i=int(np.argmin(fr[:lag//k])); 
    else: i=0
    z=np.roll(y,-i); j=int(np.argmin(abs(z[:200])+(np.diff(z[:201])<0)*9)); y=np.roll(z,-j)
    dry=y; y=filt(filt(y,horn),top); y=ring(y,ir)
    y*=.36/np.sqrt((y**2).mean()) if n!='horn' else .34/np.sqrt((y**2).mean())
    p=abs(y).max(); 
    if p>.97: y=np.tanh(y/.97*1.0)*.97 if p>1.25 else y*.97/p
    seam=abs(y[0]-y[-1]); print('loop %.2f s, peak %.2f, rms %.2f, step at the seam %.4f, biggest step inside %.4f'%(len(y)/R,abs(y).max(),np.sqrt((y**2).mean()),seam,abs(np.diff(y)).max()))
    w.write('t.wav',R,np.round(np.clip(y,-1,1)*32767).astype('int16')); subprocess.run(['ffmpeg','-v','error','-y','-i','t.wav','-c:a','flac','-compression_level','12','-map_metadata','-1',f'{OUT}/{out}.flac'],check=True)
