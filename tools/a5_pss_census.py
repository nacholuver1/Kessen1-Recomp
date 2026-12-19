"""A5: census of all MOVIE/*.PSS on the ISO (read-only, local). Output ../work/a5_census.json + a5_census.tsv
Parses: pack headers (SCR, mux rate), system header, PES streams, video ES (sequence hdr/ext, GOP, picture types, picture coding ext), private stream 1 (substream bytes, SShd), audio statistics."""
import struct,re,json,sys,os,collections,ctypes,hashlib
ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(),0x4000)  # BELOW_NORMAL
ISO='F:/Kessen/Kessen (USA).iso'
L=[l.split('\t') for l in open('F:/Kessen/work/k1/filelist2.txt').read().splitlines()[1:]]
movies=[(p,int(lba),int(sz)) for p,lba,sz,*_ in L if p.startswith('MOVIE/') and p.endswith('.PSS')]
FPS={1:23.976,2:24,3:25,4:29.97,5:30,6:50,7:59.94,8:60}
def scr(b):
    v=int.from_bytes(b[4:10],'big')
    base=((v>>43)&7)<<30|((v>>27)&0x7fff)<<15|((v>>11)&0x7fff)
    return base
def parse(fobj,lba,sz):
    fobj.seek(lba*2048); d=fobj.read(sz)
    r={'size':sz}; i=0; n=len(d)
    sids=collections.Counter(); vid=[]; aud=[]; packs=0; first_scr=last_scr=None; pes_len=collections.Counter()
    vpts=[];apts=[]; sys_hdr=None; mux=None; pack_sizes=[]; lastpack=None; pack_stuff=collections.Counter()
    while i+6<=n:
        if d[i:i+3]!=b'\0\0\1':
            j=d.find(b'\0\0\1',i)
            if j<0: break
            r.setdefault('resync',0); r['resync']+=1; i=j; continue
        sid=d[i+3]
        if sid==0xba:
            if d[i+4]>>6!=1: r['mpeg1_pack']=True; i+=12; continue
            s=scr(d[i:i+14]); packs+=1
            if first_scr is None: first_scr=s
            last_scr=s
            if mux is None: mux=((int.from_bytes(d[i+10:i+13],'big'))>>2)*50
            st=d[i+13]&7; pack_stuff[st]+=1
            if lastpack is not None: pack_sizes.append(i-lastpack)
            lastpack=i; i+=14+st; continue
        if sid==0xb9: break
        ln=struct.unpack_from('>H',d,i+4)[0]
        sids[hex(sid)]+=1; pes_len[ln]+=1
        if sid==0xbb and sys_hdr is None: sys_hdr=d[i+6:i+6+ln].hex()
        if sid in (0xe0,0xbd) or (0xc0<=sid<=0xdf):
            fl2=d[i+7]; hl=d[i+8]; p0=i+9+hl; pts=None
            if fl2&0x80:
                b=d[i+9:i+14]; pts=((b[0]>>1)&7)<<30|(b[1]<<22)|((b[2]>>1)<<15)|(b[3]<<7)|(b[4]>>1)
            payload=d[p0:i+6+ln]
            if sid==0xe0: vid.append(payload); 
            else: aud.append((sid,payload))
            if pts is not None: (vpts if sid==0xe0 else apts).append(pts)
        i+=6+ln
    r['packs']=packs; r['pack_size_distinct']=sorted(collections.Counter(pack_sizes).items(),key=lambda x:-x[1])[:3]
    r['pack_stuffing']=dict(pack_stuff); r['sids']=dict(sids); r['pes_len_top']=pes_len.most_common(3)
    r['sys_hdr']=sys_hdr; r['mux_rate_Bps']=mux
    r['scr_dur_s']=round((last_scr-first_scr)/90000,2) if packs>1 else 0
    if vpts: r['vpts_first_s']=round(vpts[0]/90000,3); r['vpts_last_s']=round(vpts[-1]/90000,3)
    if apts: r['apts_first_s']=round(apts[0]/90000,3); r['apts_last_s']=round(apts[-1]/90000,3)
    # ---- video ES
    es=b''.join(vid); r['video_es_bytes']=len(es)
    seqs=collections.Counter(); exts=collections.Counter(); pce=collections.Counter(); ptypes=[]; gops=[]; gopflags=collections.Counter(); cur=[]
    nseq=0
    for m in re.finditer(rb'\x00\x00\x01(\xb3|\xb5|\xb8|\x00)',es):
        c=m.group(1)[0]; p=m.end()
        if c==0xb3:
            nseq+=1; v=es[p:p+8]
            w=(v[0]<<4)|(v[1]>>4); h=((v[1]&15)<<8)|v[2]; ar=v[3]>>4; fr=v[3]&15
            br=(v[4]<<10)|(v[5]<<2)|(v[6]>>6); vbv=((v[6]&0x1f)<<5)|(v[7]>>3); cp=(v[7]>>2)&1
            q=es[p+7]; iq=(q>>1)&1
            seqs[(w,h,ar,fr,br,vbv,cp,iq)]+=1
        elif c==0xb5:
            eid=es[p]>>4
            if eid==1:
                v=es[p:p+6]; prof=((v[0]&15)<<4|v[1]>>4); prog=(v[1]>>3)&1; chroma=(v[1]>>1)&3
                exts[('seqext',hex(prof),'prog' if prog else 'interl','chroma',chroma,'lowdelay',(es[p+5]>>7)&1 if len(es)>p+5 else None)]+=1
            elif eid==8:
                v=es[p:p+5]
                pstruct=v[2]&3; tff=(v[3]>>7)&1; fpd=(v[3]>>6)&1; cmv=(v[3]>>5)&1; qst=(v[3]>>4)&1; ivf=(v[3]>>3)&1; alt=(v[3]>>2)&1; rff=(v[3]>>1)&1; prog=(v[4]>>7)&1
                dcp=(v[2]>>2)&3
                pce[('struct',pstruct,'tff',tff,'fpfd',fpd,'prog_frame',prog,'rff',rff,'dcprec',dcp)]+=1
        elif c==0xb8:
            if cur: gops.append(''.join(cur)); cur=[]
            gopflags[(es[p+3]>>6)&1 if len(es)>p+3 else None]+=1  # closed_gop bit is bit 6 of 4th byte
        elif c==0:
            t=(es[p+1]>>3)&7; ptypes.append(t); cur.append('?IPBD'[t])
    if cur: gops.append(''.join(cur))
    r['nseq']=nseq; r['seq_distinct']=[(list(k),v) for k,v in seqs.most_common(4)]
    r['seq_ext']=[(list(k),v) for k,v in exts.most_common(3)]; r['pic_coding_ext']=[(list(k),v) for k,v in pce.most_common(4)]
    r['pictures']=len(ptypes); r['ptype_counts']={'IPB'[t-1] if t in(1,2,3) else str(t):c for t,c in collections.Counter(ptypes).items()}
    gc=collections.Counter(gops); r['gop_patterns_top']=gc.most_common(3); r['ngops']=len(gops)
    r['gop_closed_bit']=dict(gopflags)
    if seqs:
        fr=list(seqs)[0][3]; r['fps']=FPS.get(fr); 
        if FPS.get(fr): r['duration_s_frames']=round(len(ptypes)/FPS[fr],2)
    # ---- audio
    subs=collections.Counter(); astreams=collections.Counter(); abytes=0; sshd=None; adata=bytearray(); abyte_by=collections.Counter(); first_aud_off=None
    for sid,pl in aud:
        astreams[hex(sid)]+=1; subs[pl[:2].hex()]+=1
        if sid==0xbd and len(pl)>=4:
            body=pl[4:]
            if sshd is None and body[:4]==b'SShd':
                f=struct.unpack_from('<6I',body,8); sshd={'size':struct.unpack_from('<I',body,4)[0],'codec':hex(f[0]),'rate':f[1],'ch':f[2],'interleave':hex(f[3]),'loop_start':hex(f[4]),'loop_end':hex(f[5])}
                # next chunk
                nxt=body[8+sshd['size']:8+sshd['size']+8]; sshd['next_chunk']=nxt[:4].decode('latin1')+':'+str(struct.unpack_from('<I',nxt,4)[0]) if len(nxt)==8 else ''
                body=body[8+sshd['size']+(8 if nxt[:4]==b'SSbd' else 0):]
            abytes+=len(body); 
            if len(adata)<1<<20: adata+=body
    r['audio_pes']=dict(astreams); r['audio_sub_prefix2']=dict(subs.most_common(4)); r['audio_payload_bytes']=abytes
    r['sshd']=sshd
    dur=r.get('duration_s_frames') or r.get('scr_dur_s')
    if dur and abytes: r['audio_Bps']=round(abytes/dur)
    # codec statistics on first 1MB of audio payload
    a=bytes(adata[:1<<20])
    if len(a)>=4096:
        best=None
        for al in range(16):
            blk=a[al:al+16*(len(a)//16-1)]
            ok=sum(1 for k in range(1,len(blk),16) if blk[k]<8); tot=len(blk)//16
            if best is None or ok/tot>best[1]: best=(al,round(ok/tot,3))
        r['adpcm_flagbyte_best_align']=best
        s16=struct.unpack_from('<%dh'%(len(a)//2-1),a,0)
        import statistics
        d1=sum(abs(s16[k+1]-s16[k]) for k in range(0,len(s16)-2,2))/max(1,len(s16)//2); d2=sum(abs(s16[k])for k in range(0,len(s16),2))/max(1,len(s16)//2)
        r['pcm16_smooth_ratio']=round(d1/max(d2,1),3)
    r['md5_head']=hashlib.md5(d[:65536]).hexdigest()[:8]
    return r
if __name__=='__main__':
    f=open(ISO,'rb'); out={}
    for k,(p,lba,sz) in enumerate(movies):
        out[p]=parse(f,lba,sz); print(k,p,sz,out[p].get('fps'),out[p].get('duration_s_frames'),out[p].get('sshd'),flush=True)
    json.dump(out,open('F:/Kessen/k1proj/work/a5_census.json','w'),indent=1)
