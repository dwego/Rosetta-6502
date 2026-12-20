import json,sys,os
d=sys.argv[1]
for i in range(256):
    s=open(f'{d}/{i:02x}.json').read()
    cases=[]; dec=json.JSONDecoder(); p=s.index('{')
    while True:
        try: o,p=dec.raw_decode(s,p)
        except ValueError:
            break
        cases.append(o); 
        while p<len(s) and s[p] in ',\n\r ': p+=1
    for c in cases:
        def st(x): return f"{x['pc']} {x['s']} {x['a']} {x['x']} {x['y']} {x['p']} {len(x['ram'])} "+' '.join(f'{a} {v}' for a,v in x['ram'])
        print(i,st(c['initial']),st(c['final']),len(c['cycles']))
