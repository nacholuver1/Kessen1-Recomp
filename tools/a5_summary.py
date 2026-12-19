import json,collections
R=json.load(open('E:/Kessen/k1proj/work/a5_census.json'))
print('files',len(R),'total bytes',sum(r['size'] for r in R.values()))
def key(r):
    s=r['seq_distinct']
    return {
     'seq(w,h,aspect,frcode,br18,vbv,cp,iqm)':tuple(tuple(x[0]) for x in s),
     'seq_ext':tuple(tuple(x[0]) for x in r['seq_ext']),
     'pce':tuple(tuple(x[0]) for x in r['pic_coding_ext']),
     'sshd':tuple((r['sshd'] or {}).get(k) for k in ('codec','rate','ch','interleave','loop_start','loop_end')),
     'sids':tuple(sorted(r['sids'])),
     'audio_sub':tuple(sorted(r['audio_sub_prefix2'])),
     'gop_top':tuple(g for g,_ in r['gop_patterns_top'][:1]),
     'pack':(tuple(x[0] for x in r['pack_size_distinct'][:1]),tuple(sorted(r['pack_stuffing']))),
     'mux':r['mux_rate_Bps'],'sys_hdr':r['sys_hdr'],'pes_top':tuple(x[0] for x in r['pes_len_top'][:2]),'fps':r['fps']}
for k in key(next(iter(R.values()))):
    c=collections.Counter(key(r)[k] for r in R.values())
    print('\n##',k,len(c),'variants'); 
    for v,n in c.most_common(8): print('  ',n,v)
# anomalies
print('\nANOMALIES')
for p,r in R.items():
    a=[]
    if r.get('resync'): a.append('resync %d'%r['resync'])
    if r.get('mpeg1_pack'): a.append('mpeg1 pack')
    if r['nseq']<1: a.append('no seq hdr')
    if len(r['seq_distinct'])>1: a.append('multiple seq hdr variants')
    if r['sshd'] is None: a.append('no SShd')
    d1=r.get('duration_s_frames'); d2=r['scr_dur_s']
    if d1 and abs(d1-d2)>1.0: a.append('dur frames %.2f vs scr %.2f'%(d1,d2))
    ap=r.get('audio_payload_bytes'); 
    if r.get('adpcm_flagbyte_best_align',(0,0))[1]<0.99: a.append('adpcm flag test %s'%(r.get('adpcm_flagbyte_best_align'),))
    if r['sshd'] and r['sshd']['next_chunk'].split(':')[0]!='SSbd': a.append('chunk '+r['sshd']['next_chunk'])
    if r['sshd'] and r['sshd']['next_chunk'].startswith('SSbd'):
        sb=int(r['sshd']['next_chunk'].split(':')[1])
        if abs(sb-ap)>2048: a.append('SSbd %d vs got %d'%(sb,ap))
    if r['ptype_counts'].get('D') or r['ptype_counts'].get('4'): a.append('D pictures')
    if a: print(' ',p,'; '.join(a))
tot=sum(r['duration_s_frames'] or 0 for r in R.values()); print('\ntotal duration h',round(tot/3600,2)); 
d=[(r['duration_s_frames'],p) for p,r in R.items()]; print('shortest',min(d),'longest',max(d))
bys=collections.Counter(); 
for p,r in R.items(): bys[p.split('/')[1].split('_')[0].split('.')[0]]+=1
print('name prefixes',dict(bys))
print('audio Bps range',min(r['audio_Bps'] for r in R.values()),max(r['audio_Bps'] for r in R.values()))
print('video bitrate (bytes/s) range', min(r['video_es_bytes']/r['duration_s_frames'] for r in R.values()),max(r['video_es_bytes']/r['duration_s_frames'] for r in R.values()))
print('A/V PTS first diff range',min(r.get('apts_first_s',0)-r.get('vpts_first_s',0) for r in R.values()),max(r.get('apts_first_s',0)-r.get('vpts_first_s',0) for r in R.values()))
